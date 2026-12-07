#include "src/platform/SystemUsageMetrics.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#if defined(_M_IX86) || defined(_M_X64)
#include <intrin.h>
#endif
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <sys/sysctl.h>
#elif defined(__linux__) || defined(__ANDROID__)
#include <sys/types.h>
#include <unistd.h>
#ifdef __linux__
#include <dlfcn.h>
#endif
#endif
#if (defined(__i386__) || defined(__x86_64__)) && !defined(_WIN32)
#include <cpuid.h>
#endif

namespace platform
{
	namespace
	{
		constexpr double kSampleIntervalMs = 1000.0;

		std::string ReadProcessorName()
		{
			std::string name;
#if defined(__linux__) || defined(__ANDROID__)
			std::ifstream cpuInfo("/proc/cpuinfo");
			std::string line;
			while (std::getline(cpuInfo, line))
			{
				const std::size_t separator = line.find(':');
				if (separator == std::string::npos) continue;
				const std::string key = line.substr(0, separator);
				if (key != "model name" && key != "Hardware" && key != "Model") continue;
				name = line.substr(separator + 1);
				const std::size_t first = name.find_first_not_of(" \t");
				if (first == std::string::npos) continue;
				name.erase(0, first);
				break;
			}
#elif defined(__APPLE__)
			char brand[256]{};
			std::size_t size = sizeof(brand);
			if (sysctlbyname("machdep.cpu.brand_string", brand, &size, nullptr, 0) == 0)
				name = brand;
#elif defined(_WIN32) && (defined(_M_IX86) || defined(_M_X64))
			int registers[4]{};
			__cpuid(registers, 0x80000000);
			if (static_cast<unsigned int>(registers[0]) >= 0x80000004)
			{
				char brand[49]{};
				for (int leaf = 0; leaf < 3; ++leaf)
				{
					int brandRegisters[4]{};
					__cpuid(brandRegisters, 0x80000002 + leaf);
					std::memcpy(brand + leaf * 16, brandRegisters, sizeof(brandRegisters));
				}
				name = brand;
			}
#elif (defined(__i386__) || defined(__x86_64__)) && !defined(_WIN32)
			unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
			if (__get_cpuid_max(0x80000000, nullptr) >= 0x80000004)
			{
				char brand[49]{};
				for (unsigned int leaf = 0; leaf < 3; ++leaf)
				{
					__get_cpuid(0x80000002 + leaf, &eax, &ebx, &ecx, &edx);
					std::memcpy(brand + leaf * 16, &eax, sizeof(eax));
					std::memcpy(brand + leaf * 16 + 4, &ebx, sizeof(ebx));
					std::memcpy(brand + leaf * 16 + 8, &ecx, sizeof(ecx));
					std::memcpy(brand + leaf * 16 + 12, &edx, sizeof(edx));
				}
				name = brand;
			}
#endif
			const std::size_t first = name.find_first_not_of(" \t\r\n");
			if (first == std::string::npos) return "CPU";
			const std::size_t last = name.find_last_not_of(" \t\r\n");
			name = name.substr(first, last - first + 1);
			return name.empty() ? "CPU" : name;
		}

#if defined(_WIN32)
		bool ReadCpuCounters(double& total, double& idle)
		{
			FILETIME idleTime{}, kernelTime{}, userTime{};
			if (!GetSystemTimes(&idleTime, &kernelTime, &userTime)) return false;
			const auto toUint64 = [](const FILETIME& time)
			{
				ULARGE_INTEGER value{};
				value.LowPart = time.dwLowDateTime;
				value.HighPart = time.dwHighDateTime;
				return static_cast<std::uint64_t>(value.QuadPart);
			};
			idle = static_cast<double>(toUint64(idleTime));
			total = idle + static_cast<double>(toUint64(kernelTime) - toUint64(idleTime)) +
				static_cast<double>(toUint64(userTime));
			return total > 0.0;
		}

		bool ReadMemoryUsage(std::uint64_t& usedBytes, std::uint64_t& totalBytes, double& percent)
		{
			MEMORYSTATUSEX status{};
			status.dwLength = sizeof(status);
			if (!GlobalMemoryStatusEx(&status) || status.ullTotalPhys == 0) return false;
			totalBytes = status.ullTotalPhys;
			usedBytes = status.ullTotalPhys - status.ullAvailPhys;
			percent = 100.0 * static_cast<double>(usedBytes) / static_cast<double>(totalBytes);
			return true;
		}
#elif defined(__APPLE__)
		bool ReadCpuCounters(double& total, double& idle)
		{
			host_cpu_load_info_data_t info{};
			mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
			if (host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO,
				reinterpret_cast<host_info_t>(&info), &count) != KERN_SUCCESS) return false;
			total = 0.0;
			for (const natural_t tick : info.cpu_ticks) total += tick;
			idle = static_cast<double>(info.cpu_ticks[CPU_STATE_IDLE]);
			return total > 0.0;
		}

		bool ReadMemoryUsage(std::uint64_t& usedBytes, std::uint64_t& totalBytes, double& percent)
		{
			vm_statistics64_data_t vm{};
			mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
			if (host_statistics64(mach_host_self(), HOST_VM_INFO64,
				reinterpret_cast<host_info64_t>(&vm), &count) != KERN_SUCCESS) return false;
			std::size_t valueSize = sizeof(totalBytes);
			int mib[] = { CTL_HW, HW_MEMSIZE };
			if (sysctl(mib, 2, &totalBytes, &valueSize, nullptr, 0) != 0 || totalBytes == 0) return false;
			const vm_size_t pageSize = vm_page_size;
			const std::uint64_t availablePages = static_cast<std::uint64_t>(vm.free_count) +
				static_cast<std::uint64_t>(vm.inactive_count);
			const std::uint64_t availableBytes = std::min(totalBytes,
				availablePages * static_cast<std::uint64_t>(pageSize));
			usedBytes = totalBytes - availableBytes;
			percent = 100.0 * static_cast<double>(usedBytes) / static_cast<double>(totalBytes);
			return true;
		}
#elif defined(__linux__) || defined(__ANDROID__)
		bool ReadCpuCounters(double& total, double& idle)
		{
			std::ifstream stat("/proc/stat");
			std::string label;
			double user = 0.0, nice = 0.0, system = 0.0, idleTicks = 0.0;
			double iowait = 0.0, irq = 0.0, softirq = 0.0, steal = 0.0;
			if (!(stat >> label >> user >> nice >> system >> idleTicks >> iowait >>
				irq >> softirq >> steal) || label != "cpu") return false;
			total = user + nice + system + idleTicks + iowait + irq + softirq + steal;
			idle = idleTicks + iowait;
			return total > 0.0;
		}

		bool ReadMemoryUsage(std::uint64_t& usedBytes, std::uint64_t& totalBytes, double& percent)
		{
			std::ifstream meminfo("/proc/meminfo");
			std::string key, unit;
			std::uint64_t totalKb = 0, availableKb = 0;
			std::uint64_t value = 0;
			while (meminfo >> key >> value >> unit)
			{
				if (key == "MemTotal:") totalKb = value;
				else if (key == "MemAvailable:") availableKb = value;
				if (totalKb > 0 && availableKb > 0) break;
			}
			if (totalKb == 0 || availableKb == 0 || availableKb > totalKb) return false;
			totalBytes = totalKb * 1024;
			usedBytes = (totalKb - availableKb) * 1024;
			percent = 100.0 * static_cast<double>(usedBytes) / static_cast<double>(totalBytes);
			return true;
		}
#endif

#if defined(__linux__) || defined(__ANDROID__)
		bool ReadDrmGpuPercent(double& percent)
		{
			const auto readPercent = [&percent](const std::filesystem::path& path)
			{
				std::ifstream input(path);
				double value = 0.0;
				if (!(input >> value) || value < 0.0 || value > 100.0) return false;
				percent = value;
				return true;
			};

			std::error_code error;
			for (std::filesystem::directory_iterator card("/sys/class/drm", error), end;
				!error && card != end; card.increment(error))
			{
				const std::string name = card->path().filename().string();
				if (name.size() < 5 || name.compare(0, 4, "card") != 0 ||
					!std::all_of(name.begin() + 4, name.end(),
						[](unsigned char value) { return value >= '0' && value <= '9'; }))
					continue;

				const std::filesystem::path device = card->path() / "device";
				if (readPercent(device / "gpu_busy_percent")) return true;
				if (readPercent(device / "gt" / "gt0" / "busy_percent") ||
					readPercent(device / "gt" / "gt0" / "gt_busy_percent") ||
					readPercent(device / "gt" / "gt0" / "gpu_busy_percent"))
					return true;

				std::error_code tileError;
				for (std::filesystem::directory_iterator tile(device, tileError), tileEnd;
					!tileError && tile != tileEnd; tile.increment(tileError))
				{
					const std::string tileName = tile->path().filename().string();
					if (tileName.rfind("tile", 0) != 0) continue;
					std::error_code gtError;
					for (std::filesystem::directory_iterator gt(tile->path(), gtError), gtEnd;
						!gtError && gt != gtEnd; gt.increment(gtError))
					{
						const std::string gtName = gt->path().filename().string();
						if (gtName.rfind("gt", 0) != 0) continue;
						if (readPercent(gt->path() / "busy_percent") ||
							readPercent(gt->path() / "gt_busy_percent") ||
							readPercent(gt->path() / "gpu_busy_percent"))
							return true;
					}
				}
			}
			return false;
		}

#ifdef __linux__
		bool ReadNvidiaGpuPercent(double& percent)
		{
			struct NvmlUtilization
			{
				unsigned int gpu;
				unsigned int memory;
			};
			using NvmlDevice = void*;
			using NvmlReturn = int;
			struct NvmlApi
			{
				void* library = dlopen("libnvidia-ml.so.1", RTLD_LAZY | RTLD_LOCAL);
				NvmlReturn (*initialize)() = library
					? reinterpret_cast<NvmlReturn (*)()>(dlsym(library, "nvmlInit_v2")) : nullptr;
				NvmlReturn (*deviceCount)(unsigned int*) = library
					? reinterpret_cast<NvmlReturn (*)(unsigned int*)>(dlsym(library, "nvmlDeviceGetCount_v2")) : nullptr;
				NvmlReturn (*deviceByIndex)(unsigned int, NvmlDevice*) = library
					? reinterpret_cast<NvmlReturn (*)(unsigned int, NvmlDevice*)>(dlsym(library, "nvmlDeviceGetHandleByIndex_v2")) : nullptr;
				NvmlReturn (*utilization)(NvmlDevice, NvmlUtilization*) = library
					? reinterpret_cast<NvmlReturn (*)(NvmlDevice, NvmlUtilization*)>(dlsym(library, "nvmlDeviceGetUtilizationRates")) : nullptr;
				bool initialized = false;
				bool initializationAttempted = false;
			};
			static NvmlApi api;
			if (!api.library || !api.initialize || !api.deviceCount ||
				!api.deviceByIndex || !api.utilization)
				return false;
			if (!api.initialized)
			{
				if (api.initializationAttempted) return false;
				api.initializationAttempted = true;
				if (api.initialize() != 0) return false;
				api.initialized = true;
			}

			unsigned int deviceCount = 0;
			if (api.deviceCount(&deviceCount) != 0 || deviceCount == 0) return false;
			double utilizationSum = 0.0;
			unsigned int sampledDevices = 0;
			for (unsigned int index = 0; index < deviceCount; ++index)
			{
				NvmlDevice device = nullptr;
				NvmlUtilization current{};
				if (api.deviceByIndex(index, &device) != 0 ||
					api.utilization(device, &current) != 0 || current.gpu > 100)
					continue;
				utilizationSum += current.gpu;
				++sampledDevices;
			}
			if (sampledDevices == 0) return false;
			percent = utilizationSum / sampledDevices;
			return true;
		}
#endif

		bool ReadGpuPercent(double& percent)
		{
#ifdef __ANDROID__
			const auto readPercent = [&percent](const char* path)
			{
				std::ifstream input(path);
				double value = 0.0;
				if (!(input >> value) || value < 0.0 || value > 100.0) return false;
				percent = value;
				return true;
			};

			if (readPercent("/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage") ||
				readPercent("/sys/class/kgsl/kgsl-3d0/gpu_busy_percent"))
				return true;
#endif
#ifdef __linux__
			if (ReadNvidiaGpuPercent(percent)) return true;
#endif
			if (ReadDrmGpuPercent(percent)) return true;
			return false;
		}
#endif
	}

	const SystemUsageSnapshot& SystemUsageSampler::Update()
	{
		const auto now = std::chrono::steady_clock::now();
		const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
			now.time_since_epoch()).count();
		if (lastUpdateMilliseconds_ >= 0 &&
			static_cast<double>(nowMs - lastUpdateMilliseconds_) < kSampleIntervalMs)
			return snapshot_;
		lastUpdateMilliseconds_ = nowMs;
		snapshot_.cpuAvailable = false;
		snapshot_.gpuAvailable = false;
		snapshot_.memoryAvailable = false;

		double total = 0.0, idle = 0.0;
#if defined(_WIN32) || defined(__APPLE__) || defined(__linux__) || defined(__ANDROID__)
		if (ReadCpuCounters(total, idle))
		{
			if (hasPreviousCpuSample_ && total > previousCpuTotal_)
			{
				const double totalDelta = total - previousCpuTotal_;
				const double idleDelta = std::max(0.0, idle - previousCpuIdle_);
				snapshot_.cpuPercent = std::clamp(100.0 * (totalDelta - idleDelta) / totalDelta, 0.0, 100.0);
				snapshot_.cpuAvailable = true;
			}
			previousCpuTotal_ = total;
			previousCpuIdle_ = idle;
			hasPreviousCpuSample_ = true;
		}
#endif

		double memoryPercent = 0.0;
		std::uint64_t memoryUsedBytes = 0;
		std::uint64_t memoryTotalBytes = 0;
#if defined(_WIN32) || defined(__APPLE__) || defined(__linux__) || defined(__ANDROID__)
		snapshot_.memoryAvailable = ReadMemoryUsage(memoryUsedBytes, memoryTotalBytes, memoryPercent);
		if (snapshot_.memoryAvailable)
		{
			snapshot_.memoryPercent = std::clamp(memoryPercent, 0.0, 100.0);
			snapshot_.memoryUsedBytes = memoryUsedBytes;
			snapshot_.memoryTotalBytes = memoryTotalBytes;
		}
#else
		snapshot_.memoryAvailable = false;
#endif

#if defined(__linux__) || defined(__ANDROID__)
		double gpuPercent = 0.0;
		const bool gpuAvailable = ReadGpuPercent(gpuPercent);
		snapshot_.gpuAvailable = gpuAvailable;
		if (gpuAvailable)
		{
			snapshot_.gpuPercent = std::clamp(gpuPercent, 0.0, 100.0);
		}
		else
		{
			snapshot_.gpuAvailable = false;
		}
#else
		snapshot_.gpuAvailable = false;
#endif
		return snapshot_;
	}

	const std::string& SystemUsageSampler::ProcessorName() const
	{
		static const std::string processorName = ReadProcessorName();
		return processorName;
	}
}
