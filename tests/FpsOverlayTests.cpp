#include "src/ui/FpsOverlay.h"
#include "src/platform/SystemUsageMetrics.h"

#include <iostream>

int main()
{
	using runtimeui::FpsOverlayMode;
	const bool cyclesThroughAllModes =
		runtimeui::NextFpsOverlayMode(FpsOverlayMode::Off) == FpsOverlayMode::Basic &&
		runtimeui::NextFpsOverlayMode(FpsOverlayMode::Basic) == FpsOverlayMode::Advanced &&
		runtimeui::NextFpsOverlayMode(FpsOverlayMode::Advanced) == FpsOverlayMode::Off;
	if (!cyclesThroughAllModes)
	{
		std::cerr << "F9 overlay mode cycle must be off -> basic -> advanced -> off\n";
		return 1;
	}

	platform::SystemUsageSampler sampler;
	if (sampler.ProcessorName().empty())
	{
		std::cerr << "Processor name must have a non-empty fallback\n";
		return 1;
	}
	const platform::SystemUsageSnapshot usage = sampler.Update();
	if (usage.cpuAvailable && (usage.cpuPercent < 0.0 || usage.cpuPercent > 100.0))
	{
		std::cerr << "System CPU utilization must be in [0, 100]\n";
		return 1;
	}
	if (usage.gpuAvailable && (usage.gpuPercent < 0.0 || usage.gpuPercent > 100.0))
	{
		std::cerr << "GPU utilization must be in [0, 100]\n";
		return 1;
	}
	if (usage.memoryAvailable && (usage.memoryPercent < 0.0 || usage.memoryPercent > 100.0))
	{
		std::cerr << "System memory utilization must be in [0, 100]\n";
		return 1;
	}
	if (usage.memoryAvailable &&
		(usage.memoryTotalBytes == 0 || usage.memoryUsedBytes > usage.memoryTotalBytes))
	{
		std::cerr << "System memory usage must be within total physical memory\n";
		return 1;
	}
	return 0;
}
