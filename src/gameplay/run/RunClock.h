#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace game::run {
inline constexpr double kTargetSeconds = 600.0;
class Clock {
public:
    void Start() { elapsed_ = 0.0; keySplit_ = -1.0; running_ = true; finished_ = false; }
    void Advance(double seconds, bool active) {
        if (running_ && active && std::isfinite(seconds) && seconds > 0.0) elapsed_ += seconds;
    }
    void MarkKey() { if (running_ && keySplit_ < 0.0) keySplit_ = elapsed_; }
    // Call once from the actual escape event. The rehearsal button uses the same freeze.
    void Finish() { if (running_) { running_ = false; finished_ = true; } }
    bool Running() const { return running_; }
    bool Finished() const { return finished_; }
    double Elapsed() const { return elapsed_; }
    double KeySplit() const { return keySplit_; }
    std::string Text() const { return Format(elapsed_); }
    double Remaining() const { return std::max(0.0, kTargetSeconds - elapsed_); }
    bool Overtime() const { return elapsed_ >= kTargetSeconds; }
    // Ceil the countdown: never show 00:00 before the full ten minutes have passed.
    std::string HudText() const {
        if (Finished()) return "TIEMPO FINAL " + Text();
        if (Overtime()) return "HUYE DE LA UAB | EXTRA +" + Format(elapsed_ - kTargetSeconds);
        return "HUYE DE LA UAB  " + Format(std::ceil(Remaining()));
    }
    static std::string Format(double duration) {
        const auto seconds = static_cast<unsigned long long>(duration < 0.0 ? 0.0 : duration);
        char text[40];
        std::snprintf(text, sizeof(text), "%02llu:%02llu", seconds / 60, seconds % 60);
        return text;
    }
private:
    double elapsed_ = 0.0, keySplit_ = -1.0;
    bool running_ = false, finished_ = false;
};
}
