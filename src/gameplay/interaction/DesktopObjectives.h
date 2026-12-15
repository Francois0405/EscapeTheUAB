#pragma once
// Presentation data only. Authoritative gameplay state is provided by the app.
#include <array>
#include <cmath>
#include <cstdint>

namespace game::objectives {
enum class Id : unsigned { Phone, Move, Door, Puzzle, Key, Escape, Broom, Stain, Code, Pieces, Chemical, Keycard, Water, Servers };
inline constexpr unsigned kMaxRows = 14;
struct Snapshot {
    bool enabled = false;
    bool cinematic = false;
    bool phoneRequired = false;
    bool phoneCollected = false;
    bool moved = false;
    bool doorOpened = false;
    bool puzzleAvailable = false;
    bool puzzleSolved = false;
    // Piezas escondidas del puzle 1: el tablero esta bloqueado hasta encontrarlas todas.
    int hiddenPieces = 0;
    int foundPieces = 0;
    bool keyCollected = false;
    // Puzzle 2 (mixture -> green keycard). The adapter opens it once the locked lab is within reach.
    bool chemistryAvailable = false;
    bool chemistrySolved = false;
    bool keycardCollected = false;
    // Puzzle 3 (escoba -> mancha -> codigo -> caja fuerte).
    bool broomAvailable = false;
    bool broomTaken = false;
    bool stainCleaned = false;
    bool codeSolved = false;
    bool waterHeld = false;
    // The escape objective is shown only after the approved progression unlocks a real exit.
    // Solving the current final puzzle does not by itself prove that an exit exists.
    bool escapeAvailable = false;
    bool escaped = false;
    std::uint64_t generation = 0;
};
struct Row { Id id; const char* label; bool done; };
struct Rows {
    std::array<Row, kMaxRows> items{};
    unsigned count = 0;
    unsigned current = kMaxRows;
    unsigned mask = 0;
};
inline Rows Build(const Snapshot& s) {
    Rows result;
    const auto add = [&](Id id, const char* label, bool done) {
        if (done) result.mask |= 1u << static_cast<unsigned>(id);
        else if (result.current == kMaxRows) result.current = result.count;
        result.items[result.count++] = {id, label, done};
    };
    if (!s.enabled) return result;
    if (s.phoneRequired) add(Id::Phone, "Recoge el movil [E]", s.phoneCollected);
    add(Id::Move, "Muevete por el aula [WASD]", s.moved);
    add(Id::Door, "Abre una puerta [E]", s.doorOpened);
    if (s.puzzleAvailable) {
        if (s.hiddenPieces > 0) {
            const bool all = s.foundPieces >= s.hiddenPieces || s.puzzleSolved || s.keyCollected;
            add(Id::Pieces, all ? "Encuentra las piezas escondidas (2/2)" : s.foundPieces > 0
                ? "Encuentra las piezas escondidas (1/2)" : "Encuentra las piezas escondidas (0/2)", all);
        }
        add(Id::Puzzle, "Completa el puzle de las piezas", s.puzzleSolved || s.keyCollected);
        add(Id::Key, "Recoge la llave [E]", s.keyCollected);
    }
    if (s.chemistryAvailable) {
        add(Id::Chemical, "Abre la puerta cerrada y prepara la mezcla", s.chemistrySolved || s.keycardCollected);
        add(Id::Keycard, "Recoge la tarjeta verde [E]", s.keycardCollected);
    }
    if (s.broomAvailable) {
        add(Id::Broom, "Encuentra una escoba [E]", s.broomTaken || s.stainCleaned);
        add(Id::Stain, "Limpia la mancha de sangre con la escoba", s.stainCleaned);
        if (s.stainCleaned)
            add(Id::Code, "Introduce el codigo en la caja fuerte [E]", s.codeSolved);
        if (s.codeSolved) {
            add(Id::Water, "Recoge el vaso de agua de la caja fuerte [E]", s.waterHeld || s.escaped);
            add(Id::Servers, "Usa el vaso de agua en los servidores [E]", s.escaped);
        }
    }
    if (s.escapeAvailable || s.escaped) add(Id::Escape, "Encuentra la salida", s.escaped);
    return result;
}
// Do not replay old completions on first display, pause, or after a reset.
class Notices {
public:
    void Update(const Snapshot& s, const Rows& rows, double now) {
        if (!s.enabled) { initialized_ = false; label_ = nullptr; return; }
        if (!initialized_ || generation_ != s.generation || (mask_ & ~rows.mask)) {
            initialized_ = true; generation_ = s.generation;
            mask_ = rows.mask; label_ = nullptr; until_ = 0.0; return;
        }
        const unsigned added = rows.mask & ~mask_;
        mask_ = rows.mask;
        for (unsigned i = 0; i < rows.count; ++i) {
            const Row& row = rows.items[i];
            if (added & (1u << static_cast<unsigned>(row.id))) {
                label_ = row.label; until_ = now + 2.8;
            }
        }
    }
    const char* Label(double now) const { return label_ && now < until_ ? label_ : nullptr; }
private:
    bool initialized_ = false;
    std::uint64_t generation_ = 0;
    unsigned mask_ = 0;
    const char* label_ = nullptr;
    double until_ = 0.0;
};
// Marcador de un objetivo en pantalla.
// side: hacia donde esta el objetivo cuando no se ve (-1 izquierda, +1 derecha, 0 detras o indeterminado).
struct PhoneMarker { bool active = false; bool visible = false; float x = 0.0f, y = 0.0f; int side = 0; };
inline PhoneMarker ProjectPhone(float x, float y, float z, float w) {
    PhoneMarker out; out.active = true;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(w) || w <= 0.001f)
        return out;
    x /= w; y /= w; z /= w;
    if (x < -1.0f || x > 1.0f || y < -1.0f || y > 1.0f || z < -1.0f || z > 1.0f) {
        out.side = x < -1.0f ? -1 : x > 1.0f ? 1 : 0;
        return out;
    }
    out.visible = true; out.x = (x + 1.0f) * 0.5f; out.y = (1.0f - y) * 0.5f;
    return out;
}
} // namespace game::objectives
