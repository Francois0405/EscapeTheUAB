#pragma once

namespace platform
{
	struct SystemUsageSnapshot
	{
		bool cpuAvailable = false;
		double cpuPercent = 0.0;
		bool gpuAvailable = false;
		double gpuPercent = 0.0;
		bool memoryAvailable = false;
		double memoryPercent = 0.0;
	};

	class SystemUsageSampler
	{
	public:
		const SystemUsageSnapshot& Update();

	private:
		SystemUsageSnapshot snapshot_;
		double previousCpuTotal_ = 0.0;
		double previousCpuIdle_ = 0.0;
		bool hasPreviousCpuSample_ = false;
		long long lastUpdateMilliseconds_ = -1;
	};
}
