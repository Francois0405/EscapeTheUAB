#include "src/gameplay/run/RunClock.h"
#include "src/rendering/FinalSequenceVisuals.h"
#include "src/gameplay/slidingPuzzle/SlidingPuzzle.h"
#include "src/gameplay/chemicalPuzzle/chemicalPuzzle.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <limits>

static void FinalSequenceChecks() {
    using game::run::Clock;
    using game::run::Outcome;
    Clock c;
    c.Start();
    c.Advance(42.0, true, true);
    assert(c.Escape() && c.Elapsed() == 42.0 && c.FinalSequenceTime() == 0.0 && c.EndingActive());
    // The run clock is stopped at validation, not at the end of the animation.
    c.Advance(5.0, true, true);
    assert(c.Elapsed() == 42.0 && !c.Running());
    game::run::FinalCueTracker cues;
    int splash = 0, shortCircuit = 0, react = 0;
    double last = c.FinalSequenceTime();
    for (int i = 0; i < 400 && c.EndingActive(); ++i) {
        c.AdvanceEnding(0.05, true);
        const auto cue = cues.Advance(c.FinalSequenceTime());
        splash += cue.splash; shortCircuit += cue.shortCircuit; react += cue.hirityReact;
        assert(c.FinalSequenceTime() < 0.0 || c.FinalSequenceTime() >= last);
        if (c.FinalSequenceTime() >= 0.0) last = c.FinalSequenceTime();
    }
    assert(splash == 1 && shortCircuit == 1 && react == 1);   // runs once
    assert(c.FinalSequenceTime() < 0.0 && !c.EndingActive() && c.Result() == Outcome::Escaped && c.Elapsed() == 42.0);
    assert(std::abs(c.CinematicTime() - Clock::kVictoryDuration) < 1e-9);
    // The sequence is bounded: soft green overload, racks off one by one, corruption retreats, nothing strobes.
    const auto start = game::run::EvaluateFinalSequence(0.0), mid = game::run::EvaluateFinalSequence(1.5),
        end = game::run::EvaluateFinalSequence(4.4), after = game::run::EvaluateFinalSequence(game::run::kFinalSequenceSeconds);
    assert(start.active && start.overload == 0.0f && mid.overload > 0.5f && end.overload < 0.4f && !after.active);
    assert(mid.rackLevel[0] < 1.0f && mid.rackLevel[7] == 1.0f && end.rackLevel[7] == 0.0f && end.rackLevel[0] == 0.0f);
    float previous = -1.0f;
    for (int i = 0; i < game::run::kFinalRackCount; ++i) {
        const float level = game::run::EvaluateFinalSequence(2.2).rackLevel[static_cast<std::size_t>(i)];
        assert(level >= previous - 1e-6f); previous = level;   // progressive order
    }
    assert(mid.corruptionRetreat > start.corruptionRetreat && end.corruptionRetreat > 0.9f);
    float maxStep = 0.0f, prev = 0.0f;
    for (int i = 0; i <= 460; ++i) {
        const float level = game::run::EvaluateFinalSequence(i * 0.01).overload;
        if (i) maxStep = std::max(maxStep, std::abs(level - prev));
        prev = level;
    }
    assert(maxStep < 0.06f);   // no flash: the level changes smoothly frame to frame
    // Restart resets everything; a late joiner receives the result without replaying the sequence.
    c.Start();
    assert(c.FinalSequenceTime() < 0.0 && c.Result() == Outcome::None && c.EndingTime() == 0.0);
    Clock client;
    client.ApplyAuthority(10.0, false, true, Outcome::Escaped);
    assert(client.FinalSequenceTime() < 0.0 && !client.EndingActive());
    Clock guest;
    guest.ApplyAuthority(1.0, true, false, Outcome::None);
    guest.ApplyAuthority(42.0, false, true, Outcome::Escaped);
    assert(guest.FinalSequenceTime() == 0.0 && guest.EndingActive());   // a connected client plays it in step with the host
    // Hirity green: exact palette, no change when off, never above the discrete spark budget.
    namespace ho = rendering::hirity_overload;
    assert(ho::Tint(0.0f, 3.0) == glm::vec3(1.0f));
    assert(std::abs(ho::kMainSrgb[0] - 0x34 / 255.0f) < 1e-6f && std::abs(ho::kMainSrgb[1] - 0xCE / 255.0f) < 1e-6f &&
        std::abs(ho::kCoreSrgb[2] - 0xB0 / 255.0f) < 1e-6f);
    for (double s = 0.0; s < 6.0; s += 0.013) {
        const glm::vec3 tint = ho::Tint(1.0f, s);
        assert(tint.g > tint.r && tint.g > 1.0f && tint.r < tint.g * 0.6f && std::isfinite(tint.b));   // green dominates, not blue
    }
    int sparkSteps = 0;
    for (int i = 0; i < 140; ++i) sparkSteps += ho::Spark(i / 14.0 + 0.001) > 0.0f;
    assert(sparkSteps > 0 && sparkSteps < 40);   // discrete, sparse
}

int main() {
    FinalSequenceChecks();
    game::run::Clock clock;
    clock.Advance(100, true);
    assert(clock.Elapsed() == 0 && clock.Text() == "00:00");
    clock.Start();
    assert(clock.HudText() == "HUYE DE LA UAB  00:00 AM");
    clock.Advance(0.1, true);
    assert(clock.HudText() == "HUYE DE LA UAB  00:00 AM");
    clock.Start();
    clock.Advance(30, true); // intro
    clock.Advance(90, false); // pause
    clock.Advance(90, true);
    clock.MarkKey();
    assert(clock.KeySplit() == 120 && clock.Text() == "02:00");
    assert(clock.HudText() == "HUYE DE LA UAB  01:00 AM");
    clock.Advance(479.5, true);
    assert(clock.HudText() == "HUYE DE LA UAB  05:00 AM" && !clock.Overtime());
    clock.Advance(0.5, true);
    assert(clock.Text() == "10:00" && clock.Running());
    assert(clock.HudText() == "HUYE DE LA UAB | EXTRA +00:00" && clock.Overtime());
    clock.Advance(32, true);
    clock.Advance(-1, true);
    clock.Advance(std::numeric_limits<double>::quiet_NaN(), true);
    clock.MarkKey();
    assert(clock.KeySplit() == 120 && clock.Text() == "10:32");
    assert(clock.HudText() == "HUYE DE LA UAB | EXTRA +00:32");
    clock.Finish();
    clock.Advance(120, true);
    assert(clock.Finished() && clock.Text() == "10:32" && clock.HudText() == "TIEMPO FINAL 10:32");
    clock.Start();
    clock.Advance(432, true);
    clock.Finish();
    assert(!clock.Overtime() && clock.HudText() == "TIEMPO FINAL 07:12");
    clock.Start();
    assert(clock.Running() && !clock.Finished() && clock.KeySplit() < 0 && clock.Text() == "00:00");

    using game::run::Outcome;
    assert(clock.Result() == Outcome::None && !clock.IsPreview());
    clock.Advance(599.75, true, true);
    clock.Advance(120, false, true);
    assert(clock.Running() && clock.HudText() == "HUYE DE LA UAB  05:00 AM");
    clock.Advance(4, true, true);
    assert(clock.Finished() && clock.Result() == Outcome::TimeExpired && clock.Text() == "10:00");
    assert(!clock.Escape() && !clock.Preview(Outcome::Escaped));
    clock.Advance(600, true, true);
    assert(clock.Elapsed() == 600);
    clock.Start();
    clock.Advance(451, true, true);
    clock.MarkKey();
    assert(clock.Escape() && clock.Result() == Outcome::Escaped && !clock.IsPreview());
    assert(!clock.Escape() && !clock.Preview(Outcome::TimeExpired));
    clock.Advance(300, true, true);
    assert(clock.Text() == "07:31" && clock.KeySplit() == 451);
    clock.Start();
    assert(clock.Result() == Outcome::None && clock.KeySplit() < 0 && clock.Elapsed() == 0);
    clock.Finish();
    assert(clock.Result() == Outcome::None && !clock.Escape());
    assert(clock.Preview(Outcome::Escaped) && clock.IsPreview());
    clock.Start();
    assert(clock.Preview(Outcome::TimeExpired) && clock.IsPreview() && clock.Elapsed() == 600);
    clock.Start();
    clock.Advance(601, true); // LAN/Quest soft target unchanged
    assert(clock.Running() && clock.Result() == Outcome::None && clock.Overtime());

    for (int hour = 0; hour <= 6; ++hour) {
        clock.Start();
        if (hour > 0) clock.Advance(hour*100.0,true,true);
        assert(clock.NightHour() == hour);
    }
    assert(clock.EndingActive());
    assert(!clock.AdvanceEnding(0.5,false) && clock.EndingTime() == 0.0);
    int voices = 0;
    for (int i=0;i<100;++i) if(clock.AdvanceEnding(0.1,true)) ++voices;
    assert(voices == 1 && !clock.EndingActive() && clock.Elapsed() == 600.0);
    clock.Start();
    clock.Advance(10,true,true);
    assert(clock.Escape() && clock.EndingActive());
    for (int i=0;i<100;++i) assert(!clock.AdvanceEnding(0.1,true));
    assert(!clock.EndingActive() && clock.Elapsed() == 10.0);
    clock.Start();
    assert(clock.EndingTime() == 0.0 && !clock.EndingActive());

    // Exact limit: 599.9 s is still a run, 600 s is a defeat, and there is never extra time.
    game::run::Clock limit;
    limit.Start();
    limit.Advance(599.9, true, true);
    assert(limit.Result() == Outcome::None && limit.Running() && !limit.Overtime());
    limit.Advance(0.1001, true, true);
    assert(limit.Result() == Outcome::TimeExpired && limit.Elapsed() == 600.0);
    assert(limit.HudText().find("EXTRA") == std::string::npos);

    // A client never decides; it plays the ending once, whatever the number of snapshots.
    game::run::Clock client;
    client.Start();
    client.ApplyAuthority(599.9, true, false, Outcome::None);
    client.ApplyAuthority(600.0, false, true, Outcome::TimeExpired);
    assert(client.EndingActive() && client.EndingTime() == 0.0);
    client.AdvanceEnding(0.1, true);
    client.ApplyAuthority(600.0, false, true, Outcome::TimeExpired);
    assert(client.EndingTime() > 0.0);
    // A late joiner gets the result without replaying the ending.
    game::run::Clock late;
    late.Start();
    late.ApplyAuthority(600.0, false, true, Outcome::TimeExpired);
    assert(late.Result() == Outcome::TimeExpired && !late.EndingActive());

    SlidingPuzzle board;
    board.iniciar();
    assert(!board.estaResuelto() && board.m_indiceHueco == 5);
    int distance = 0;
    for (int i = 0; i < 16; ++i) {
        if (const int v = board.getPieza(i / 4, i % 4); v)
            distance += std::abs(i / 4 - (v - 1) / 4) + std::abs(i % 4 - (v - 1) % 4);
    }
    assert(distance == 6); // lower bound, attained by the following solution
    assert(!board.mover(0, 0) && !board.mover(-1, 0));
    const int solution[] = {6, 7, 8, 12, 11, 15};
    for (int wanted : solution) {
        bool moved = false;
        for (int i = 0; i < 16 && !moved; ++i)
            if (board.getPieza(i / 4, i % 4) == wanted) {
                moved = board.mover(i / 4, i % 4);
                assert(moved);
            }
        assert(moved);
    }
    assert(board.estaResuelto());
    board.iniciar();
    assert(!board.estaResuelto());
    // A user can make arbitrary legal moves, including reversals. The developer
    // mode follows real inverse slides all the way back to the solved board.
    assert(board.mover(0, 1));
    assert(board.mover(0, 2));
    assert(board.mover(0, 1));
    int reversed = 0;
    while (!board.estaResuelto()) {
        assert(!board.historial().empty());
        const int from = board.historial().back();
        assert(board.mover(from / 4, from % 4));
        assert(++reversed < 100);
    }
    assert(board.historial().empty());
    std::cout << "DemoRunTests: PASS (clock, pause, split, results, previews, six-slide optimal solution, reset)\n";
}
