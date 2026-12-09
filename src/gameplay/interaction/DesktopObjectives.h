#pragma once
// Presentation data only. Authoritative gameplay state is provided by the app.
#include <array>
#include <cmath>
#include <cstdint>

namespace game::objectives {
enum class Id : unsigned { Phone, Move, Door, Puzzle, Key, Escape };
struct Snapshot {
    bool enabled = false;
    bool cinematic = false;
    bool phoneRequired = false;
    bool phoneCollected = false;
    bool moved = false;
    bool doorOpened = false;
    bool puzzleAvailable = false;
    bool puzzleSolved = false;
    bool keyCollected = false;
    bool escaped = false;
    std::uint64_t generation = 0;
};
struct Row { Id id; const char* label; bool done; };
struct Rows {
    std::array<Row, 6> items{};
    unsigned count = 0;
    unsigned current = 6;
    unsigned mask = 0;
};
inline Rows Build(const Snapshot& s) {
    Rows result;
    const auto add = [&](Id id, const char* label, bool done) {
        if (done) result.mask |= 1u << static_cast<unsigned>(id);
        else if (result.current == 6) result.current = result.count;
        result.items[result.count++] = {id, label, done};
    };
    if (!s.enabled) return result;
    if (s.phoneRequired) add(Id::Phone, "Recoge el movil [E]", s.phoneCollected);
    add(Id::Move, "Muevete por el aula [WASD]", s.moved);
    add(Id::Door, "Abre una puerta [E]", s.doorOpened);
    if (s.puzzleAvailable) {
        add(Id::Puzzle, "Completa el puzle de las piezas", s.puzzleSolved || s.keyCollected);
        add(Id::Key, "Recoge la llave [E]", s.keyCollected);
    }
    add(Id::Escape, "Encuentra la salida", s.escaped);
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
struct PhoneMarker { bool active = false; bool visible = false; float x = 0.0f, y = 0.0f; };
inline PhoneMarker ProjectPhone(float x, float y, float z, float w) {
    PhoneMarker out; out.active = true;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(w) || w <= 0.001f)
        return out;
    x /= w; y /= w; z /= w;
    if (x < -1.0f || x > 1.0f || y < -1.0f || y > 1.0f || z < -1.0f || z > 1.0f) return out;
    out.visible = true; out.x = (x + 1.0f) * 0.5f; out.y = (1.0f - y) * 0.5f;
    return out;
}
} // namespace game::objectives
