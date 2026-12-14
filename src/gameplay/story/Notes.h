#pragma once
// The last escapee's papers. Reading is local to each player: it grants no key, solves nothing and pauses nothing.
#include <array>
#include <string_view>

namespace game::story
{
	struct Note { const char* objectId; const char* title; const char* body; };

	inline constexpr std::array<Note, 3> kNotes{{
		{"story_last_escapee_note", "Mi último intento",
			"Si estás leyendo esto, significa que no conseguí escapar.\n\n"
			"La flor del laboratorio no es un simple adorno. Sus colores esconden la combinación de los frascos. "
			"Dejé mis apuntes cerca del experimento.\n\n"
			"La sangre oculta algo importante. No abandones la búsqueda.\n\n"
			"Hay algo al final del laberinto. Si consigues llegar hasta allí, busca la caja fuerte. "
			"No pude terminar lo que empecé.\n\n"
			"No te rindas. - El último que intentó escapar."},
		{"story_flower_note", "La combinación",
			"Cuenta cuántas veces aparece cada color de la flor. Cada aparición corresponde a una dosis del frasco "
			"de ese color. Vierte las cantidades en el recipiente; el orden no importa.\n\n"
			"Cuando tengas la mezcla preparada, llévala al televisor para comprobarla. Si te equivocas, tendrás que "
			"empezar de nuevo."},
		{"story_maze_note", "NO DES LA VUELTA",
			"Al final del laberinto hay una caja fuerte. Llegué hasta ella, pero no conseguí terminar mi huida. "
			"Si has llegado hasta aquí, sigue adelante. Lo que buscas está al fondo.\n\n"
			"- El último que intentó escapar."},
	}};
	inline constexpr int kNoteCount = static_cast<int>(kNotes.size());

	inline int NoteIndex(std::string_view objectId)
	{
		for (int i = 0; i < kNoteCount; ++i)
			if (objectId == kNotes[static_cast<std::size_t>(i)].objectId) return i;
		return -1;
	}

	// Documents this player has found, for re-reading.
	class Journal
	{
	public:
		// True only the first time.
		bool Add(int note)
		{
			if (note < 0 || note >= kNoteCount || Has(note)) return false;
			found_ |= 1u << note;
			return true;
		}
		bool Has(int note) const { return note >= 0 && note < kNoteCount && (found_ & (1u << note)) != 0; }
		bool Empty() const { return found_ == 0; }
		// Next found note from `note` in the given direction; `note` itself when there is no other.
		int Step(int note, int direction) const
		{
			for (int i = 1; i <= kNoteCount; ++i) {
				const int next = ((note + i * (direction < 0 ? -1 : 1)) % kNoteCount + kNoteCount) % kNoteCount;
				if (Has(next)) return next;
			}
			return note;
		}
		void Reset() { found_ = 0; }
	private:
		unsigned found_{};
	};
}
