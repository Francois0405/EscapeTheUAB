#include "src/gameplay/run/RunClock.h"
#include "src/gameplay/slidingPuzzle/SlidingPuzzle.h"
#include "src/gameplay/chemicalPuzzle/chemicalPuzzle.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <limits>

int main() {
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
