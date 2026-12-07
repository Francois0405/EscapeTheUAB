#pragma once

#include <cstdint>

namespace runtimeui
{
	enum class FpsOverlayMode : std::uint8_t
	{
		Off,
		Basic,
		Advanced
	};

	constexpr FpsOverlayMode NextFpsOverlayMode(FpsOverlayMode mode)
	{
		switch (mode)
		{
		case FpsOverlayMode::Off: return FpsOverlayMode::Basic;
		case FpsOverlayMode::Basic: return FpsOverlayMode::Advanced;
		default: return FpsOverlayMode::Off;
		}
	}
}
