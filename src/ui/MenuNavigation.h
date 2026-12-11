#pragma once

// Pure menu-navigation model (no ImGui, no GLFW): held buttons -> press events with controlled repeat, focus
// movement that skips disabled rows, per-page focus memory and the "who is driving" input mode. The cinematic
// menu feeds it every frame; tests drive it with simulated input.

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace ui::nav {

struct Held {
	bool up = false, down = false, left = false, right = false;
	bool confirm = false, back = false;
};

struct Events {
	bool up = false, down = false, left = false, right = false;
	bool confirm = false, back = false;
	bool any() const { return up || down || left || right || confirm || back; }
};

struct RepeatConfig {
	float delay = 0.42f;     // seconds a direction is held before it repeats
	float interval = 0.11f;  // seconds between repeats afterwards
};

// Turns raw stick values into directions with hysteresis; the dominant axis wins so a diagonal never fires twice.
struct StickDigitizer {
	float press = 0.55f, release = 0.35f;
	bool up = false, down = false, left = false, right = false;
	void Update(float x, float y) {
		if (!std::isfinite(x)) x = 0.0f;
		if (!std::isfinite(y)) y = 0.0f;
		const bool horizontal = std::fabs(x) >= std::fabs(y);
		auto axis = [&](bool& negative, bool& positive, float value, bool dominant) {
			const float threshold = (negative || positive) ? release : press;
			negative = dominant && value < -threshold;
			positive = dominant && value > threshold;
		};
		axis(left, right, x, horizontal);
		axis(up, down, y, !horizontal);
	}
};

class Input {
public:
	explicit Input(RepeatConfig config = {}) : config_(config) {}

	// Directions repeat while held; confirm/back fire once per press. Opposite directions held together cancel.
	Events Update(Held held, float dt) {
		if (held.up && held.down) held.up = held.down = false;
		if (held.left && held.right) held.left = held.right = false;
		Events out;
		out.up = Direction(0, held.up, dt);
		out.down = Direction(1, held.down, dt);
		out.left = Direction(2, held.left, dt);
		out.right = Direction(3, held.right, dt);
		out.confirm = Edge(4, held.confirm);
		out.back = Edge(5, held.back);
		return out;
	}

	// Called when a menu opens: whatever is already held (the Options press that opened it, a Cross still down)
	// must not fire again until it is released.
	void Swallow(const Held& held) {
		const bool now[6] = { held.up, held.down, held.left, held.right, held.confirm, held.back };
		for (int i = 0; i < 6; ++i) { wasDown_[i] = now[i]; heldTime_[i] = 0.0f; repeating_[i] = false; swallowed_[i] = now[i]; }
	}

private:
	bool Edge(int i, bool down) {
		if (!down) { swallowed_[i] = false; wasDown_[i] = false; return false; }
		if (swallowed_[i]) return false;
		const bool fire = !wasDown_[i];
		wasDown_[i] = true;
		return fire;
	}
	bool Direction(int i, bool down, float dt) {
		if (!down) { wasDown_[i] = false; swallowed_[i] = false; heldTime_[i] = 0.0f; repeating_[i] = false; return false; }
		if (swallowed_[i]) return false;
		if (!wasDown_[i]) { wasDown_[i] = true; heldTime_[i] = 0.0f; repeating_[i] = false; return true; }
		heldTime_[i] += std::clamp(dt, 0.0f, 0.1f);
		const float limit = repeating_[i] ? config_.interval : config_.delay;
		if (heldTime_[i] < limit) return false;
		heldTime_[i] -= limit;
		repeating_[i] = true;
		return true;
	}

	RepeatConfig config_;
	std::array<bool, 6> wasDown_{}, swallowed_{}, repeating_{};
	std::array<float, 6> heldTime_{};
};

// Row selection for one page. Rows register themselves while drawing; the model needs last frame's layout.
class Focus {
public:
	void Resize(int count) {
		count_ = std::max(0, count);
		if (disabled_.size() != static_cast<std::size_t>(count_)) disabled_.resize(count_, false);
		Clamp();
	}
	void SetDisabled(int row, bool disabled) {
		if (row >= 0 && row < count_) { disabled_[row] = disabled; Clamp(); }
	}
	bool Disabled(int row) const { return row >= 0 && row < count_ && disabled_[row]; }
	int count() const { return count_; }
	int index() const { return index_; }
	void Set(int row) { index_ = row; Clamp(); }
	// Moves with wrap-around, skipping disabled rows; stays put if every row is disabled.
	void Move(int direction) {
		if (count_ <= 0 || direction == 0) return;
		const int step = direction > 0 ? 1 : -1;
		int next = index_;
		for (int i = 0; i < count_; ++i) {
			next = (next + step + count_) % count_;
			if (!Disabled(next)) { index_ = next; return; }
		}
	}
private:
	void Clamp() {
		if (count_ <= 0) { index_ = 0; return; }
		index_ = std::clamp(index_, 0, count_ - 1);
		if (Disabled(index_)) {
			for (int i = 0; i < count_; ++i) if (!Disabled(i)) { index_ = i; return; }
		}
	}
	int count_ = 0, index_ = 0;
	std::vector<bool> disabled_;
};

// Remembers the focused row of each page so returning from a submenu restores it.
template <int Pages>
class FocusMemory {
public:
	void Save(int page, int row) { if (page >= 0 && page < Pages) rows_[page] = row; }
	int Restore(int page) const { return page >= 0 && page < Pages ? rows_[page] : 0; }
	void Clear() { rows_.fill(0); }
private:
	std::array<int, Pages> rows_{};
};

// Who is driving the menu. The focus highlight shows for Keyboard and Pad; Mouse follows the hovered row.
enum class Mode { Mouse, Keyboard, Pad };

class ModeTracker {
public:
	Mode mode() const { return mode_; }
	// A menu just opened: start in the mode of the last used device and ignore cursor noise briefly (warping the
	// cursor on pause, or DS4Windows driving the cursor from the touchpad, must not hide the focus).
	void Open(Mode initial, float graceSeconds = 0.5f) { mode_ = initial == Mode::Mouse ? Mode::Keyboard : initial; grace_ = graceSeconds; travelled_ = 0.0f; }
	void Frame(float dt, float mouseDx, float mouseDy, bool mouseClicked, Mode navigationMode, bool navigationActivity) {
		if (grace_ > 0.0f) grace_ = std::max(0.0f, grace_ - std::clamp(dt, 0.0f, 0.1f));
		if (navigationActivity) { mode_ = navigationMode == Mode::Mouse ? Mode::Keyboard : navigationMode; travelled_ = 0.0f; return; }
		if (mouseClicked) { mode_ = Mode::Mouse; travelled_ = 0.0f; return; }
		if (grace_ > 0.0f) return;
		const float moved = std::hypot(std::isfinite(mouseDx) ? mouseDx : 0.0f, std::isfinite(mouseDy) ? mouseDy : 0.0f);
		if (moved <= 0.0f) { travelled_ = std::max(0.0f, travelled_ - dt * 20.0f); return; }
		travelled_ += moved;
		if (travelled_ >= threshold_) { mode_ = Mode::Mouse; travelled_ = 0.0f; }
	}
private:
	Mode mode_ = Mode::Keyboard;
	float grace_ = 0.0f, travelled_ = 0.0f, threshold_ = 12.0f;
};

}
