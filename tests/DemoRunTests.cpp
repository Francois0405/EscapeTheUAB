#include "src/gameplay/run/RunClock.h"
#include "src/gameplay/slidingPuzzle/SlidingPuzzle.h"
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
    assert(clock.HudText() == "HUYE DE LA UAB  10:00");
    clock.Advance(0.1, true);
    assert(clock.HudText() == "HUYE DE LA UAB  10:00");
    clock.Start();
    clock.Advance(30, true); // intro
    clock.Advance(90, false); // pause
    clock.Advance(90, true);
    clock.MarkKey();
    assert(clock.KeySplit() == 120 && clock.Text() == "02:00");
    assert(clock.HudText() == "HUYE DE LA UAB  08:00");
    clock.Advance(479.5, true);
    assert(clock.HudText() == "HUYE DE LA UAB  00:01" && !clock.Overtime());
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
    std::cout << "DemoRunTests: PASS (clock, pause, split, six-slide optimal solution, reset)\n";
}
