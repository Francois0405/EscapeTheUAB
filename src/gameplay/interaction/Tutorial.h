#pragma once

// Portable tutorial state: adapters provide confirmed gameplay events and render the prompt.
// Quest can consume the same state without importing desktop UI, input or application globals.
namespace game::tutorial
{
    enum class Event { Move, OpenDoor, Grab, Throw, PuzzleMove, PuzzleKey };
    enum class Platform { Desktop, QuestControllers };
    class State
    {
    public:
        void Reset() { completed = 0; }
        void Observe(Event event) { completed |= (1u << static_cast<unsigned>(event)); }
        bool Has(Event event) const { return (completed & (1u << static_cast<unsigned>(event))) != 0; }
        const char* Prompt(Platform platform) const
        {
            const bool vr = platform == Platform::QuestControllers;
            if (!Has(Event::Move)) return vr ? "Joystick izquierdo: moverte. Mantén pulsado el joystick izquierdo para correr" : "WASD: moverte";
            if (!Has(Event::OpenDoor)) return vr ? "Apunta a una puerta y pulsa el gatillo derecho" : "Apunta a una puerta y pulsa E para abrir";
            if (!Has(Event::Grab)) return vr ? "Apunta a un objeto y manten Grip para agarrar" : "Apunta a un objeto y pulsa E para cogerlo";
            if (!Has(Event::Throw)) return vr ? "Manten y suelta el gatillo derecho para lanzar" : "Manten E y sueltala para lanzar";
            if (!Has(Event::PuzzleMove)) return vr ? "Apunta a una pieza y pulsa el gatillo derecho" : "Apunta a una pieza del puzle y pulsa E";
            return nullptr;
        }
    private:
        unsigned completed = 0;
    };
}
