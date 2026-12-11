#pragma once

// Teclado numerico del dispositivo del puzle 3. Logica pura (sin escena ni UI) para poder probarla:
// acumula digitos, borra, y valida contra el codigo oculto bajo la mancha de sangre.
#include <cstddef>
#include <string>
#include <string_view>

namespace game::puzzle3 {

inline constexpr std::string_view kSolution = "4695";   // el mismo numero que dibuja assets/ui/puzzle3_code.png
inline constexpr std::size_t kCodeLength = 4;

class CodeLock {
public:
    enum class Result { Incomplete, Wrong, Correct };

    // Acepta '0'..'9'. Devuelve false si el digito se ignora (no es digito o el codigo ya esta completo).
    bool Press(char digit)
    {
        if (m_solved || digit < '0' || digit > '9' || m_entry.size() >= kCodeLength) return false;
        m_entry.push_back(digit);
        return true;
    }
    bool Backspace()
    {
        if (m_solved || m_entry.empty()) return false;
        m_entry.pop_back();
        return true;
    }
    void Clear() { m_entry.clear(); }

    Result Submit()
    {
        if (m_solved) return Result::Correct;
        if (m_entry.size() < kCodeLength) return Result::Incomplete;
        if (m_entry == kSolution) { m_solved = true; return Result::Correct; }
        ++m_failures;
        m_entry.clear();
        return Result::Wrong;
    }

    const std::string& Entry() const { return m_entry; }
    bool Solved() const { return m_solved; }
    int Failures() const { return m_failures; }
    void ApplyAuthoritativeResult(bool solved, int failures)
    {
        if (m_solved != solved || m_failures != (failures < 0 ? 0 : failures)) m_entry.clear();
        m_solved = solved;
        m_failures = failures < 0 ? 0 : failures;
    }
    void Reset() { m_entry.clear(); m_solved = false; m_failures = 0; }

private:
    std::string m_entry;
    bool m_solved = false;
    int m_failures = 0;
};

} // namespace game::puzzle3
