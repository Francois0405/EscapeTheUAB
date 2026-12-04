#pragma once

#ifdef ENTORNVGI_LOAD_DIAGNOSTICS

#include "src/scene/ObjTextureCache.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>

namespace scene::load_diagnostics
{
	struct HirityVariantStats
	{
		std::uint64_t attempts = 0;
		std::uint64_t successfulLoads = 0;
		double lastLoadMs = 0.0;
		double totalLoadMs = 0.0;
	};

	struct SceneLoadReport
	{
		std::string path;
		bool succeeded = false;
		double elapsedMs = 0.0;
		std::uint64_t objRequests = 0;
		std::uint64_t objLoads = 0;
		std::uint64_t objReuses = 0;
		std::uint64_t textureRequests = 0;
		std::uint64_t textureLoads = 0;
		std::uint64_t textureHits = 0;
		std::uint64_t hirityVariantLoads = 0;
		std::uint64_t estimatedTextureBytes = 0;
	};

	struct Stats
	{
		std::uint64_t sceneLoadAttempts = 0;
		std::uint64_t sceneLoadSuccesses = 0;
		std::uint64_t sceneLoadFailures = 0;
		double totalSceneLoadMs = 0.0;
		std::uint64_t objRequests = 0;
		std::uint64_t objLoads = 0;
		std::uint64_t objReuses = 0;
		std::uint64_t hirityVariantLoads = 0;
		SceneLoadReport lastScene;
		std::array<HirityVariantStats, 13> hirityVariants{};
	};

	inline Stats& MutableStats()
	{
		static Stats stats;
		return stats;
	}

	inline Stats GetStats()
	{
		return MutableStats();
	}

	inline void RecordObjModelRequested() { ++MutableStats().objRequests; }
	inline void RecordObjModelLoaded() { ++MutableStats().objLoads; }
	inline void RecordObjModelReused() { ++MutableStats().objReuses; }

	inline void RecordHirityVariantLoad(int variant, bool succeeded, double elapsedMs)
	{
		if (variant < 0 || variant >= static_cast<int>(MutableStats().hirityVariants.size())) return;
		auto& stats = MutableStats();
		auto& variantStats = stats.hirityVariants[static_cast<std::size_t>(variant)];
		++variantStats.attempts;
		if (succeeded)
		{
			++variantStats.successfulLoads;
			++stats.hirityVariantLoads;
		}
		variantStats.lastLoadMs = elapsedMs;
		variantStats.totalLoadMs += elapsedMs;
		std::clog << "[LoadDiag] Hirity variante " << variant
			<< (succeeded ? " cargada en " : " no cargada en ")
			<< elapsedMs << " ms\n";
	}

	class ScopedHirityVariantLoad
	{
	public:
		explicit ScopedHirityVariantLoad(int variant)
			: m_variant(variant), m_started(std::chrono::steady_clock::now())
		{
		}

		~ScopedHirityVariantLoad()
		{
			const auto elapsed = std::chrono::duration<double, std::milli>(
				std::chrono::steady_clock::now() - m_started).count();
			RecordHirityVariantLoad(m_variant, m_succeeded, elapsed);
		}

		void SetSucceeded() { m_succeeded = true; }

	private:
		int m_variant;
		std::chrono::steady_clock::time_point m_started;
		bool m_succeeded = false;
	};

	class ScopedSceneLoad
	{
	public:
		explicit ScopedSceneLoad(const std::filesystem::path& path)
			: m_path(path.string()),
			m_started(std::chrono::steady_clock::now()),
			m_before(GetStats()),
			m_texturesBefore(objtextures::GetCacheStats())
		{
		}

		~ScopedSceneLoad()
		{
			const double elapsed = std::chrono::duration<double, std::milli>(
				std::chrono::steady_clock::now() - m_started).count();
			const Stats after = GetStats();
			const objtextures::CacheStats textures = objtextures::GetCacheStats();

			auto& stats = MutableStats();
			SceneLoadReport report;
			report.path = m_path;
			report.succeeded = m_succeeded;
			report.elapsedMs = elapsed;
			report.objRequests = after.objRequests - m_before.objRequests;
			report.objLoads = after.objLoads - m_before.objLoads;
			report.objReuses = after.objReuses - m_before.objReuses;
			report.textureRequests = textures.requests - m_texturesBefore.requests;
			report.textureLoads = textures.actualLoads - m_texturesBefore.actualLoads;
			report.textureHits = textures.hits - m_texturesBefore.hits;
			report.hirityVariantLoads = after.hirityVariantLoads - m_before.hirityVariantLoads;
			report.estimatedTextureBytes = textures.estimatedBytes;
			stats.lastScene = report;
			++stats.sceneLoadAttempts;
			stats.totalSceneLoadMs += elapsed;
			if (m_succeeded) ++stats.sceneLoadSuccesses;
			else ++stats.sceneLoadFailures;

			std::clog << "[LoadDiag] Escena " << (m_succeeded ? "cargada" : "fallida")
				<< " (" << m_path << "): " << elapsed << " ms"
				<< " | OBJ solicitados/cargados/reutilizados: " << report.objRequests
				<< '/' << report.objLoads << '/' << report.objReuses
				<< " | texturas OBJ/MTL solicitadas/cargas reales/aciertos: "
				<< report.textureRequests << '/' << report.textureLoads << '/' << report.textureHits
				<< " | variantes Hirity cargadas: " << report.hirityVariantLoads
				<< " | memoria OBJ/MTL estimada, mipmaps incluidos: "
				<< report.estimatedTextureBytes << " bytes (no es una medicion de memoria GPU)\n";
		}

		void SetSucceeded() { m_succeeded = true; }

	private:
		std::string m_path;
		std::chrono::steady_clock::time_point m_started;
		Stats m_before;
		objtextures::CacheStats m_texturesBefore;
		bool m_succeeded = false;
	};
}

#endif
