#pragma once

// Platform-neutral life cycle of the baked light-visibility grid (LightVisibilityBake.h / LightVisibilityCache.h).
// Pure CPU: no GL, no Android headers, no globals. The Quest renderer owns one and uploads what it publishes; a desktop
// unit test drives the same object with a real scene, so the invalidation rules are tested where they can be.
//
// Where the grid comes from, in order, on a worker thread (the render thread never waits):
//   1. SHIPPED  a grid generated on desktop and packaged next to the assets (tools/lightvis_bake.cpp). It is keyed on the
//               bytes of the scene JSON, NOT on floats hashed on another CPU/compiler, so the key is identical on every
//               platform. The lamp keys are rewritten locally from the scene that is actually loaded.
//   2. CACHE    a previous local bake in the writable cache directory (content key, machine-local floats).
//   3. BAKE     compute it (few threads, low priority) and store it in the cache.
// While no valid grid exists the shader uses the exact per-fragment path (uBakedLighting = false).
//
// Rules (same as desktop, see docs/lighting-hybrid-v2/DESIGN.md section 2):
//   - static occluders changed         -> drop the whole grid, rebuild
//   - a lamp is new / moved / edited   -> its channel is -1 (exact path) until a new grid arrives; the rest keeps the grid
//   - colour, intensity, on/off, flicker never reach this class (they are runtime uniforms)

#include "src/rendering/LightVisibilityBake.h"
#include "src/rendering/LightVisibilityCache.h"
#include "src/rendering/PhongOccluders.h"
#include "src/rendering/SceneLightUniforms.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace rendering
{
	// Relative folder (under the asset root) and parameters of the shipped grid.
	constexpr char kShippedGridDirectory[] = "lightvis";
	constexpr float kBakeVoxel = 0.2f;
	constexpr std::size_t kBakeMaxVoxels = 1500000;

	// Key of the shipped file: FNV-1a over the bake version, the bake parameters and the exact scene JSON bytes.
	// Pure integer arithmetic over bytes, so desktop (MSVC) and Quest (clang/arm64) agree bit for bit.
	inline std::uint64_t ShippedGridKey(std::string_view sceneBytes, float voxel = kBakeVoxel, std::size_t maxVoxels = kBakeMaxVoxels)
	{
		cache_detail::Fnv f;
		f.Value(kLightVisibilityBakeVersion);
		f.Value(voxel); f.Value(static_cast<std::uint64_t>(maxVoxels));
		f.Bytes(sceneBytes.data(), sceneBytes.size());
		return f.h ? f.h : 1ull;
	}

	// Content key of the STATIC occluders only (what invalidates the whole grid). Lamps are keyed separately so that
	// editing one lamp does not throw the grid away.
	inline std::uint64_t LightVisibilityOccluderKey(const OccluderSet& occluders)
	{
		cache_detail::Fnv f;
		f.Value(kLightVisibilityBakeVersion);
		f.Value(occluders.direct); f.Value(occluders.indirect);
		for (int i = 0; i < occluders.direct; ++i) f.Value(occluders.block.direct[static_cast<std::size_t>(i)]);
		for (int i = 0; i < occluders.indirect; ++i) f.Value(occluders.block.indirect[static_cast<std::size_t>(i)]);
		for (const OccluderGpu& wall : occluders.block.portalWalls)
		{
			if (wall.half[3] < 0.5f) break;
			f.Value(wall);
		}
		return f.h;
	}

	// GPU memory of the eight 3D textures (RGBA8, no mip-maps): 4 fine visibility + 4 half-resolution bounce.
	struct GridMemory { std::size_t fineBytes = 0, bounceBytes = 0; std::size_t total() const { return fineBytes + bounceBytes; } };
	inline GridMemory GridTextureBytes(const glm::ivec3& dim)
	{
		GridMemory m;
		const std::size_t fine = static_cast<std::size_t>(std::max(dim.x, 0)) * static_cast<std::size_t>(std::max(dim.y, 0)) * static_cast<std::size_t>(std::max(dim.z, 0));
		m.fineBytes = fine * 4 * 4;                       // 4 textures x RGBA8
		m.bounceBytes = (fine / 8) * 4 * 4;               // dim/2 on every axis
		return m;
	}

	// Slot -> bake channel for the 17 shader slots. `slotLamps` are the lamps uploaded to slots 4.. in slot order (the very
	// list the renderer uploaded, never a second selection). Slots 0..3 and unknown/moved lamps are -1 (exact path).
	inline std::array<int, kMaxLights> BuildChannelTable(const LightVisibilityGrid& grid, const std::vector<SceneLight>& slotLamps)
	{
		std::array<int, kMaxLights> table{};
		table.fill(-1);
		if (!grid.valid) return table;
		for (std::size_t j = 0; j < slotLamps.size() && static_cast<std::size_t>(kFirstSceneLightSlot) + j < table.size(); ++j)
			table[static_cast<std::size_t>(kFirstSceneLightSlot) + j] = grid.ChannelOf(LampGeometryKey(slotLamps[j]));
		return table;
	}

	class BakedLightingController
	{
	public:
		struct Options
		{
			std::filesystem::path shippedDirectory;   // folder holding lightvis_<key>.bin, empty = no shipped grid
			std::uint64_t shippedKey = 0;             // ShippedGridKey of the scene JSON, 0 = no shipped grid
			std::filesystem::path cacheDirectory;     // writable, empty = no disk cache
			bool allowBake = true;                    // false: only shipped/cache (never compute)
			unsigned bakeThreads = 2;                 // compute threads while baking (Quest: keep the XR threads free)
			int bakeNice = 10;                        // Android: nice value of the bake thread (inherited by its helpers)
		};
		enum class Source { None, Shipped, Cache, Baked };

		BakedLightingController() = default;
		BakedLightingController(const BakedLightingController&) = delete;
		BakedLightingController& operator=(const BakedLightingController&) = delete;

		void Configure(Options options) { options_ = std::move(options); }
		// Capability check failed or the A/B switch is set: never build or publish a grid.
		void Disable() { disabled_ = true; DropGrid(); job_.reset(); }
		[[nodiscard]] bool Disabled() const { return disabled_; }

		// Same thread as the renderer that reads Grid() (the Quest render loop): the grid pointer is swapped only here and in
		// PollJob(). Cheap enough for a couple of calls per second. Never blocks. `objects` are the scene objects.
		void Update(const std::vector<SceneObject>& objects)
		{
			if (disabled_) return;
			const std::vector<SceneLight> declared = BuildDeclaredLamps(objects);
			const OccluderSet occluders = BuildOccluders(objects);
			const std::uint64_t occKey = LightVisibilityOccluderKey(occluders);
			std::vector<std::uint64_t> lampKeys;
			for (std::size_t k = 0; k < declared.size() && k < static_cast<std::size_t>(kBakedLampChannels); ++k) lampKeys.push_back(LampGeometryKey(declared[k]));
			if (!haveInitial_) { haveInitial_ = true; initialOccKey_ = occKey; initialLampKeys_ = lampKeys; }
			lastOccKey_ = occKey;

			Poll(occKey);
			if (grid_ && gridOccKey_ != occKey) DropGrid();   // geometry changed: nothing baked can be trusted

			// A rebuild is only worth it when some current lamp has no channel (new or moved), or there is no grid.
			bool missingLamp = false;
			for (const std::uint64_t key : lampKeys) if (!grid_ || grid_->ChannelOf(key) < 0) { missingLamp = true; break; }
			if (lampKeys.empty()) missingLamp = false;   // nothing to bake
			const std::uint64_t attempt = occKey * 1099511628211ull ^ HashKeys(lampKeys);
			if (!job_ && missingLamp && (!attempted_ || attemptedKey_ != attempt))
				Launch(occluders, declared, occKey, lampKeys, attempt);
		}

		// Only collects a finished build (no scene walk). For callers whose scene is frozen after the first Update(), e.g. Quest,
		// where the uploaded lamps and occluders are fixed at Load and the grid must describe exactly those.
		void PollJob() { if (!disabled_ && haveInitial_) Poll(lastOccKey_); }

		[[nodiscard]] bool GridValid() const { return grid_ && grid_->valid; }
		[[nodiscard]] bool Baking() const { return job_ != nullptr; }
		// Bumps every time the published grid changes (a new grid arrived or the grid was dropped).
		[[nodiscard]] std::uint64_t Generation() const { return generation_; }
		[[nodiscard]] const LightVisibilityGrid* Grid() const { return grid_ ? grid_.get() : nullptr; }
		[[nodiscard]] Source GridSource() const { return source_; }
		[[nodiscard]] double LastBuildMilliseconds() const { return lastMs_; }
		[[nodiscard]] std::array<int, kMaxLights> ChannelTable(const std::vector<SceneLight>& slotLamps) const
		{
			if (!grid_) { std::array<int, kMaxLights> none{}; none.fill(-1); return none; }
			return BuildChannelTable(*grid_, slotLamps);
		}
		// After the renderer copied the planes to the GPU: free the CPU copy (about the same size as the textures).
		void DiscardTexels()
		{
			if (!grid_) return;
			for (auto& plane : grid_->texels) { plane.clear(); plane.shrink_to_fit(); }
			for (auto& plane : grid_->bounce) { plane.clear(); plane.shrink_to_fit(); }
		}

	private:
		struct Job
		{
			std::atomic<bool> done{false};
			LightVisibilityGrid grid;
			Source source = Source::None;
			double ms = 0.0;
			std::uint64_t occKey = 0;
		};

		static std::uint64_t HashKeys(const std::vector<std::uint64_t>& keys)
		{
			cache_detail::Fnv f;
			for (const std::uint64_t k : keys) f.Value(k);
			return f.h;
		}

		void DropGrid()
		{
			if (grid_) { grid_.reset(); source_ = Source::None; ++generation_; }
		}

		void Poll(std::uint64_t currentOccKey)
		{
			if (!job_ || !job_->done.load(std::memory_order_acquire)) return;
			std::shared_ptr<Job> job = std::move(job_);
			job_.reset();
			// Accept only a grid built for the geometry we have now. Lamps are matched per channel, so a lamp that moved
			// meanwhile simply reads -1 and the next Update() decides whether another build is needed.
			if (!job->grid.valid || job->occKey != currentOccKey) return;
			grid_ = std::make_shared<LightVisibilityGrid>(std::move(job->grid));
			gridOccKey_ = job->occKey; source_ = job->source; lastMs_ = job->ms;
			++generation_;
		}

		void Launch(const OccluderSet& occluders, const std::vector<SceneLight>& declared, std::uint64_t occKey,
			const std::vector<std::uint64_t>& lampKeys, std::uint64_t attempt)
		{
			attempted_ = true; attemptedKey_ = attempt;
			// The shipped grid describes the scene as packaged; once geometry or lamps deviate it must not be used.
			const bool useShipped = options_.shippedKey != 0 && !options_.shippedDirectory.empty() && occKey == initialOccKey_ && lampKeys == initialLampKeys_;
			auto job = std::make_shared<Job>();
			job->occKey = occKey;
			job_ = job;
			const Options options = options_;
			// Detached on purpose: Release()/shutdown must not wait for a bake. The thread owns copies of everything it reads.
			std::thread([job, options, useShipped, occluders, declared]
			{
#if defined(__ANDROID__)
				setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), options.bakeNice);   // inherited by the helper threads
#endif
				const auto start = std::chrono::steady_clock::now();
				const std::size_t expectedLamps = std::min<std::size_t>(declared.size(), static_cast<std::size_t>(kBakedLampChannels));
				LightVisibilityGrid grid;
				Source source = Source::None;
				if (useShipped && LoadLightVisibility(options.shippedDirectory, options.shippedKey, grid))
				{
					if (grid.lampCount == static_cast<int>(expectedLamps))
					{
						// Same scene JSON => same declared order. Re-key the channels from THIS platform's lamps.
						grid.lampKeys.fill(0);
						for (std::size_t k = 0; k < expectedLamps; ++k) grid.lampKeys[k] = LampGeometryKey(declared[k]);
						source = Source::Shipped;
					}
					else grid = LightVisibilityGrid{};
				}
				if (!grid.valid && !declared.empty())
				{
					const std::uint64_t key = LightVisibilityKey(occluders, declared);
					if (!options.cacheDirectory.empty() && LoadLightVisibility(options.cacheDirectory, key, grid)) source = Source::Cache;
					else if (options.allowBake)
					{
						grid = BakeLightVisibility(occluders, declared, kBakeVoxel, kBakeMaxVoxels, options.bakeThreads);
						if (grid.valid)
						{
							source = Source::Baked;
							if (!options.cacheDirectory.empty()) SaveLightVisibility(options.cacheDirectory, key, grid);
						}
					}
				}
				job->grid = std::move(grid);
				job->source = source;
				job->ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
				job->done.store(true, std::memory_order_release);
			}).detach();
		}

		Options options_;
		bool disabled_ = false;
		std::shared_ptr<LightVisibilityGrid> grid_;
		std::uint64_t gridOccKey_ = 0, generation_ = 0;
		Source source_ = Source::None;
		double lastMs_ = 0.0;
		std::shared_ptr<Job> job_;
		bool haveInitial_ = false, attempted_ = false;
		std::uint64_t initialOccKey_ = 0, attemptedKey_ = 0, lastOccKey_ = 0;
		std::vector<std::uint64_t> initialLampKeys_;
	};
}
