#pragma once
#include "src/gameplay/run/FinalSequence.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace game::run {
inline constexpr double kTargetSeconds = 600.0;
enum class Outcome { None, Escaped, TimeExpired };
class Clock {
public:
    void Start() {
        elapsed_ = 0.0; keySplit_ = -1.0; running_ = true; finished_ = false;
        outcome_ = Outcome::None; preview_ = false; endingTime_ = 0.0;
    }
    // V7.5: identidad de la ejecucion de la secuencia final. Sube una vez por cada victoria que empieza (host/local al
    // resolver, cliente al recibir el resultado); no es un reloj ni un estado de victoria nuevo.
    unsigned FinalSequenceSerial() const { return finalSerial_; }
    // The deadline belongs to whoever owns the run: offline and the LAN host resolve the result,
    // a client only receives it (ApplyAuthority).
    void Advance(double seconds, bool active, bool enforceDeadline = false) {
        if (!running_ || !active || !std::isfinite(seconds) || seconds <= 0.0) return;
        elapsed_ += seconds;
        if (enforceDeadline && elapsed_ >= kTargetSeconds) {
            elapsed_ = kTargetSeconds;
            Resolve(Outcome::TimeExpired, false);
        }
    }
    // Apply host-authoritative gameplay time on clients. This only synchronizes the
    // shared run clock; per-player sanity remains local. Repeated snapshots do not
    // restart the ending animation or clear the collected key split.
    void ApplyAuthority(double elapsed, bool running, bool finished, Outcome outcome) {
        if (!std::isfinite(elapsed) || elapsed < 0.0) return;
        const bool outcomeChanged = outcome_ != outcome;
        elapsed_ = elapsed;
        running_ = running;
        finished_ = finished;
        outcome_ = outcome;
        preview_ = false;
        // A player who joins an already finished session gets the result, not a replay of its ending.
        if (outcomeChanged) endingTime_ = synced_ ? 0.0 : EndingDuration();
        if (outcomeChanged && outcome == Outcome::Escaped) ++finalSerial_;
        synced_ = true;
    }
    void MarkKey() { if (running_ && keySplit_ < 0.0) keySplit_ = elapsed_; }
    // A rehearsal freeze is not a victory/defeat. Only a validated escape event may win.
    void Finish() { if (running_) { running_ = false; finished_ = true; } }
    bool Escape() {
        if (!running_ || outcome_ != Outcome::None || Overtime()) return false;
        return Resolve(Outcome::Escaped, false);
    }
    // Developer-only preview. Never represents a legitimate escape.
    bool Preview(Outcome result) {
        if ((!running_ && !finished_) || outcome_ != Outcome::None || result == Outcome::None) return false;
        if (result == Outcome::TimeExpired) elapsed_ = kTargetSeconds;
        return Resolve(result, true);
    }
    Outcome Result() const { return outcome_; }
    bool IsPreview() const { return preview_; }
    bool Running() const { return running_; }
    bool Finished() const { return finished_; }
    double Elapsed() const { return elapsed_; }
    double KeySplit() const { return keySplit_; }
    std::string Text() const { return Format(elapsed_); }
    double Remaining() const { return std::max(0.0, kTargetSeconds - elapsed_); }
    bool Overtime() const { return elapsed_ >= kTargetSeconds; }
    // Six in-world hours in 600 active real seconds. Midnight is 00:00.
    int NightHour() const { return static_cast<int>(std::min(6.0, std::floor(elapsed_ / (kTargetSeconds / 6.0)))); }
    std::string NightText() const {
        char text[24];
        std::snprintf(text, sizeof(text), "%02d:00 AM", NightHour());
        return text;
    }
    std::string HudText() const {
        if (Finished() && Result() == Outcome::None) return "TIEMPO FINAL " + Text();
        if (Overtime() && Result() == Outcome::None) return "HUYE DE LA UAB | EXTRA +" + Format(elapsed_ - kTargetSeconds);
        return "HUYE DE LA UAB  " + NightText();
    }

    // Cinematic time is independent from gameplay time and never changes the real result.
    static constexpr double kDefeatDuration = 5.8;
    static constexpr double kVictoryDuration = 3.8;
    static constexpr double kDefeatVoiceAt = 1.65;
    double EndingDuration() const {
        return outcome_ == Outcome::Escaped ? kFinalSequenceSeconds + kVictoryDuration :
            outcome_ == Outcome::TimeExpired ? kDefeatDuration : 0.0;
    }
    double EndingTime() const { return endingTime_; }
    // V7.5: la victoria empieza con la secuencia del agua en los servidores y despues viene el amanecer de siempre.
    // Segundos desde la validacion mientras dura la secuencia; negativo si no es una victoria en curso.
    double FinalSequenceTime() const {
        return outcome_ == Outcome::Escaped && endingTime_ < kFinalSequenceSeconds ? endingTime_ : -1.0;
    }
    // Tiempo del amanecer (0 hasta que acaba la secuencia). Para la derrota es el tiempo normal del final.
    double CinematicTime() const {
        return outcome_ == Outcome::Escaped ? std::max(0.0, endingTime_ - kFinalSequenceSeconds) : endingTime_;
    }
    bool EndingActive() const { return outcome_ != Outcome::None && endingTime_ < EndingDuration(); }
    // Return true exactly once when the defeat line should play. Ignore pause/focus loss;
    // cap frame steps so a slow load cannot skip the apparition.
    bool AdvanceEnding(double seconds, bool focused) {
        if (!EndingActive() || !focused || !std::isfinite(seconds) || seconds <= 0.0) return false;
        const double before = endingTime_;
        endingTime_ = std::min(EndingDuration(), endingTime_ + std::min(0.1, seconds));
        return outcome_ == Outcome::TimeExpired && before < kDefeatVoiceAt && endingTime_ >= kDefeatVoiceAt;
    }
    static std::string Format(double duration) {
        const auto seconds = static_cast<unsigned long long>(duration < 0.0 ? 0.0 : duration);
        char text[40];
        std::snprintf(text, sizeof(text), "%02llu:%02llu", seconds / 60, seconds % 60);
        return text;
    }
private:
    bool Resolve(Outcome result, bool preview) {
        if (outcome_ != Outcome::None || result == Outcome::None) return false;
        outcome_ = result; preview_ = preview; endingTime_ = 0.0;
        if (result == Outcome::Escaped) ++finalSerial_;
        running_ = false; finished_ = true;
        return true;
    }
    Outcome outcome_ = Outcome::None;
    bool preview_ = false;
    double elapsed_ = 0.0, keySplit_ = -1.0, endingTime_ = 0.0;
    bool running_ = false, finished_ = false;
    unsigned finalSerial_ = 0;
    bool synced_ = false; // at least one host snapshot seen
};
}
