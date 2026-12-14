#pragma once

// Short gameplay messages (door denied/unlocked, key picked up). Pure presentation logic: the typewriter,
// the hold and the fade are functions of the message age, so tests need no window or clock. src/app turns the
// inventory events into messages and advances the board; src/ui only draws what the board reports.
#include "src/gameplay/inventory/KeyInventory.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/vec3.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace game::feedback
{
	inline constexpr char kDeniedText[] = "No puedo abrirla";
	inline constexpr char kUnlockedText[] = "Desbloqueado";
	inline constexpr char kMissingKeyText[] = "Falta 1 llave";
	inline constexpr char kMissingCardText[] = "Falta la tarjeta verde";
	inline constexpr char kKeyCollectedText[] = "Llave 1 recogida";
	// The world label floats this fraction of the screen height above the point it is anchored to. The lift is
	// applied on screen, not in the world, so it can never push the anchor behind the camera.
	inline constexpr float kLabelLift = 0.10f;

	enum class Tone { Denied, Unlocked, Info };

	struct Timing
	{
		float charsPerSecond = 16.0f;  // typewriter speed
		float holdSeconds = 1.8f;      // fully written text stays this long
		float fadeSeconds = 0.5f;
	};

	inline bool IsUtf8Continuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

	inline std::size_t CodepointCount(std::string_view text)
	{
		std::size_t count = 0;
		for (const char c : text) if (!IsUtf8Continuation(c)) ++count;
		return count;
	}

	inline float TypingSeconds(std::size_t codepoints, const Timing& timing = {})
	{
		return timing.charsPerSecond > 0.0f ? static_cast<float>(codepoints) / timing.charsPerSecond : 0.0f;
	}

	inline float LifetimeSeconds(std::size_t codepoints, const Timing& timing = {})
	{
		return TypingSeconds(codepoints, timing) + timing.holdSeconds + timing.fadeSeconds;
	}

	// Prefix of `text` written after `age` seconds, always cut on a UTF-8 code point boundary.
	inline std::string_view VisibleText(std::string_view text, float age, const Timing& timing = {})
	{
		if (!(age > 0.0f)) return text.substr(0, 0);
		const float written = timing.charsPerSecond > 0.0f ? age * timing.charsPerSecond : 1.0e9f;
		const std::size_t total = CodepointCount(text);
		const std::size_t wanted = written >= static_cast<float>(total) ? total : static_cast<std::size_t>(written);
		std::size_t seen = 0, bytes = 0;
		for (; bytes < text.size(); ++bytes)
			if (!IsUtf8Continuation(text[bytes]) && seen++ == wanted) break;
		return text.substr(0, bytes);
	}

	// 1 while writing and holding, then a linear fade to 0 at the end of the lifetime.
	inline float Opacity(std::size_t codepoints, float age, const Timing& timing = {})
	{
		const float fadeStart = TypingSeconds(codepoints, timing) + timing.holdSeconds;
		if (age <= fadeStart) return 1.0f;
		if (timing.fadeSeconds <= 0.0f) return 0.0f;
		return std::clamp(1.0f - (age - fadeStart) / timing.fadeSeconds, 0.0f, 1.0f);
	}

	// Screen position (0..1, y down) of the world label from the clip coordinates of its anchor. The door's
	// centre can lie outside the screen while the crosshair is on the door (close to a wide door), so the point
	// is kept inside a safe area instead of being dropped: the label stays next to the visible part of the door.
	// Behind the camera there is nothing to show (valid = false).
	struct LabelAnchor
	{
		bool valid = false;
		bool clamped = false;
		float x = 0.5f, y = 0.5f;
	};

	inline LabelAnchor ProjectLabelAnchor(float clipX, float clipY, float clipZ, float clipW,
		float marginX = 0.12f, float marginY = 0.14f, float lift = kLabelLift)
	{
		LabelAnchor anchor;
		if (!std::isfinite(clipX) || !std::isfinite(clipY) || !std::isfinite(clipZ) || !std::isfinite(clipW) ||
			clipW <= 0.001f)
			return anchor;
		const float nx = clipX / clipW, ny = clipY / clipW;
		const float x = (nx + 1.0f) * 0.5f, y = (1.0f - ny) * 0.5f - lift;
		anchor.x = std::clamp(x, marginX, 1.0f - marginX);
		anchor.y = std::clamp(y, marginY, 1.0f - marginY);
		anchor.clamped = anchor.x != x || anchor.y != y;
		anchor.valid = true;
		return anchor;
	}

	struct View
	{
		std::string_view text;     // the written part only
		std::string_view full;     // the whole message, to keep it anchored while it is being written
		float opacity = 1.0f;
		Tone tone = Tone::Info;
		glm::vec3 anchor{0.0f};    // world point; meaningful for the world message only
	};

	// One floating message next to the door and one in the lower-left corner. A new message replaces the
	// previous one in its slot; the same text that is still being written is not restarted.
	class MessageBoard
	{
	public:
		void Clear() { world_.reset(); corner_.reset(); }

		void Advance(float seconds)
		{
			if (!(seconds > 0.0f) || !std::isfinite(seconds)) return;
			Age(world_, seconds);
			Age(corner_, seconds);
		}

		void ShowWorld(std::string_view text, Tone tone, const glm::vec3& anchor) { Show(world_, text, tone, anchor); }
		void ShowCorner(std::string_view text, Tone tone) { Show(corner_, text, tone, glm::vec3(0.0f)); }

		// Maps a key-inventory event to the messages the player should see. `hit` is where the gaze ray reached
		// the door; the label is anchored there (the event position, the door's centre, is the fallback).
		void Announce(const inventory::Event& event, const glm::vec3* hit = nullptr)
		{
			const glm::vec3 above = hit ? *hit : event.position;
			switch (event.type)
			{
			case inventory::EventType::DoorDenied:
				ShowWorld(kDeniedText, Tone::Denied, above);
				ShowCorner(kMissingKeyText, Tone::Denied);
				break;
			case inventory::EventType::CardDenied:
				ShowWorld(kDeniedText, Tone::Denied, above);
				ShowCorner(kMissingCardText, Tone::Denied);
				break;
			case inventory::EventType::DoorUnlocked:
				ShowWorld(kUnlockedText, Tone::Unlocked, above);
				break;
			case inventory::EventType::KeyCollected:
				ShowCorner(kKeyCollectedText, Tone::Info);
				break;
			}
		}

		std::optional<View> World() const { return ViewOf(world_); }
		std::optional<View> Corner() const { return ViewOf(corner_); }
		bool Empty() const { return !world_ && !corner_; }

		const Timing& GetTiming() const { return timing_; }

	private:
		struct Message
		{
			std::string text;
			Tone tone = Tone::Info;
			glm::vec3 anchor{0.0f};
			float age = 0.0f;
		};

		void Age(std::optional<Message>& slot, float seconds)
		{
			if (!slot) return;
			slot->age += seconds;
			if (slot->age >= LifetimeSeconds(CodepointCount(slot->text), timing_)) slot.reset();
		}

		void Show(std::optional<Message>& slot, std::string_view text, Tone tone, const glm::vec3& anchor)
		{
			if (text.empty()) return;
			if (slot && slot->text == text && slot->tone == tone &&
				slot->age < TypingSeconds(CodepointCount(text), timing_))
				return;
			slot = Message{std::string(text), tone, anchor, 0.0f};
		}

		std::optional<View> ViewOf(const std::optional<Message>& slot) const
		{
			if (!slot) return std::nullopt;
			const std::string_view visible = VisibleText(slot->text, slot->age, timing_);
			if (visible.empty()) return std::nullopt;
			return View{visible, slot->text, Opacity(CodepointCount(slot->text), slot->age, timing_), slot->tone, slot->anchor};
		}

		Timing timing_;
		std::optional<Message> world_, corner_;
	};
}
