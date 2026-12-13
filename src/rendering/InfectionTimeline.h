#pragma once
// HIRITY_CORRUPTION_V9: pure timeline, colour and activity logic shared by desktop and Quest.
// The permanent progression only depends on the gameplay run clock (run::Clock::Elapsed());
// temporary Hirity reactions (ActivityEnvelope) never move that progression.
#include "src/rendering/InfectionLayout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>

namespace rendering::infection
{
	using Rgb = std::array<float, 3>;

	inline float Smoothstep(float edge0, float edge1, float x)
	{
		const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}
	inline float SrgbToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
	inline Rgb ToLinear(const float c[3]) { return { SrgbToLinear(c[0]), SrgbToLinear(c[1]), SrgbToLinear(c[2]) }; }
	inline Rgb Lerp(const float a[3], const float b[3], float k)
	{
		return { a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k };
	}
	inline Rgb Lerp(const Rgb& a, const Rgb& b, float k)
	{
		return { a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k };
	}

	// Run seconds sanitised for the GPU: finite, 0..kMaskSeconds. Negative means "infection off".
	inline float SanitiseSeconds(double seconds)
	{
		if (!std::isfinite(seconds) || seconds < 0.0) return 0.0f;
		return static_cast<float>(std::min(seconds, static_cast<double>(kMaskSeconds)));
	}

	// Global green->lilac mix (0 before kTransitionStart, 1 after kTransitionEnd), smoothstep as specified.
	inline float ColourMix(double seconds) { return Smoothstep(kTransitionStart, kTransitionEnd, SanitiseSeconds(seconds)); }

	// Same mix as the shader: the local clock is shifted by a moderate spatial offset in [-1,1] * spread/2.
	inline float ColourMixLocal(double seconds, float spatial01)
	{
		return Smoothstep(kTransitionStart, kTransitionEnd,
			SanitiseSeconds(seconds) + (spatial01 - 0.5f) * kSpatialSpreadSeconds);
	}

	// Fraction of a branch that appears at `appearSeconds`: 0 before it, grows over `soft` seconds, then stays 1.
	inline float RevealFactor(float appearSeconds, double nowSeconds, float soft)
	{
		return Smoothstep(appearSeconds, appearSeconds + std::max(soft, 1e-3f), SanitiseSeconds(nowSeconds));
	}

	// Progression state shown by ENTORNVGI_SERVER_CORRUPTION_PREVIEW=<seconds>. Does not alter the run clock.
	inline std::optional<double> ParsePreview(const char* text)
	{
		if (!text || !*text) return std::nullopt;
		char* end = nullptr;
		const double seconds = std::strtod(text, &end);
		if (end == text || *end != 0 || !std::isfinite(seconds) || seconds < 0.0) return std::nullopt;
		return std::min(seconds, static_cast<double>(kMaskSeconds));
	}
	inline std::optional<double> PreviewSeconds()
	{
		static const std::optional<double> value = ParsePreview(std::getenv("ENTORNVGI_SERVER_CORRUPTION_PREVIEW"));
		return value;
	}
	// Runtime override used by the dev script (`do infection N`); negative clears it.
	inline double& PreviewOverride() { static double v = -1.0; return v; }
	inline double EffectiveSeconds(double runSeconds)
	{
		if (PreviewOverride() >= 0.0) return std::min(PreviewOverride(), static_cast<double>(kMaskSeconds));
		if (const auto preview = PreviewSeconds()) return *preview;
		return runSeconds;
	}

	// Temporary reaction level published once per frame by the app (render thread only).
	inline float& VisualActivity() { static float v = 0.0f; return v; }
	inline void SetActivity(float v) { VisualActivity() = std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f; }
	inline float Activity() { return VisualActivity(); }

	// Fixture light/emission tint (hirity_core_violet_light). Max component is 1 so brightness stays authored.
	inline Rgb FixtureTint(double seconds)
	{
		const float k = ColourMix(seconds);
		Rgb c = Lerp(kGreenSrgb, kLilacSrgb, k);
		const float m = std::max({ c[0], c[1], c[2], 1e-4f });
		return { c[0] / m, c[1] / m, c[2] / m };
	}
	// Original emission (material "violet", Ke) the fixture mesh was authored with; the tint is a per-channel ratio.
	inline constexpr float kFixtureKe[3] = { 0.32f, 0.055f, 0.65f };
	inline Rgb FixtureEmissionTint(double seconds)
	{
		const Rgb t = FixtureTint(seconds);
		return { t[0] * kFixtureKe[2] / kFixtureKe[0], t[1] * kFixtureKe[2] / kFixtureKe[1], t[2] * kFixtureKe[2] / kFixtureKe[2] };
	}
	// Hirity's body tint follows the same authoritative run-clock mix without
	// changing source textures or facial variants. Values are linear-light RGB.
	inline Rgb HirityTint(double seconds) { return Lerp(ToLinear(kGreenSrgb), ToLinear(kLilacSrgb), ColourMix(seconds)); }

	// Temporary Hirity reaction layered over the permanent progression (never reverses it).
	//   speaking : a Hirity line is currently audible / on screen -> moderate pulses
	//   anomaly  : real distress events (hurt, scared, disturbing lines) -> brief intensity alteration
	class ActivityEnvelope
	{
	public:
		static constexpr float kSpeakingLevel = 0.5f;
		void Update(float delta, bool speaking, int anomalyEvents)
		{
			if (!std::isfinite(delta) || delta <= 0.0f) return;
			delta = std::min(delta, 0.1f);
			const float target = speaking ? kSpeakingLevel : 0.0f;
			const float rate = target > m_speaking ? 1.0f / 0.45f : 1.0f / 1.6f;
			m_speaking += std::clamp(target - m_speaking, -rate * delta, rate * delta);
			if (anomalyEvents > 0) m_anomaly = 1.0f;
			else m_anomaly = std::max(0.0f, m_anomaly - delta / 2.4f);
		}
		float Value() const { return std::clamp(std::max(m_speaking, m_anomaly), 0.0f, 1.0f); }
		float Anomaly() const { return m_anomaly; }
		void Reset() { m_speaking = 0.0f; m_anomaly = 0.0f; }
	private:
		float m_speaking = 0.0f;
		float m_anomaly = 0.0f;
	};
}
