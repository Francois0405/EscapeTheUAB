#pragma once
// The last escapee's papers. Reading is local to each player: it grants no key, solves nothing and pauses nothing.
#include "src/gameplay/broomPuzzle/CodeLock.h"

#include <array>
#include <cstddef>
#include <string_view>

namespace game::story
{
	struct Note { const char* objectId; const char* title; const char* body; };

	namespace detail
	{
		// El cuerpo de la nota del codigo se compone en compilacion con CodeLock::kSolution: una sola fuente de verdad.
		constexpr std::string_view kCodeHead = "Has limpiado la sangre y has podido leer el numero que ocultaba.\n\n"
			"CODIGO DE LA CAJA FUERTE:  ";
		constexpr std::string_view kCodeTail = "\n\nEs el que hay que teclear en la caja fuerte del fondo del laberinto. Puedes volver a leerlo aqui cuando quieras.";
		constexpr auto BuildCodeBody()
		{
			std::array<char, kCodeHead.size() + game::puzzle3::kSolution.size() + kCodeTail.size() + 1> out{};
			std::size_t n = 0;
			for (const char c : kCodeHead) out[n++] = c;
			for (const char c : game::puzzle3::kSolution) out[n++] = c;
			for (const char c : kCodeTail) out[n++] = c;
			out[n] = '\0';
			return out;
		}
		inline constexpr auto kCodeBody = BuildCodeBody();
	}

	inline constexpr std::array<Note, 4> kNotes{{
		{"story_last_escapee_note", "Mi último intento",
			"Si estás leyendo esto, significa que no conseguí escapar.\n\n"
			"La sangre oculta algo importante. No abandones la búsqueda.\n\n"
			"Hay algo al final del laberinto. Si consigues llegar hasta allí, busca la caja fuerte. "
			"No pude terminar lo que empecé.\n\n"
			"No te rindas. - El último que intentó escapar."},
		{"story_flower_note", "La combinación",
			"Esta es una flor especial, creada a partir de un experimento fallido con químicos. Si quieres salir de aquí, deberías "
			"recrear la combinación que usaron en aquel experimento.\n\n"
			"Necesitas usar los seis frascos de colores. Con un frasco en la mano, apunta al recipiente grande y "
			"vierte una dosis con el botón de interactuar (en Quest, el botón lateral Grip del mando derecho). "
			"Repite con cada color; el recipiente te muestra lo que llevas.\n\n"
			"Cuando tengas la mezcla preparada, coge el recipiente y llévalo al escáner (el televisor del laboratorio) "
			"para comprobarla. Si es correcta, podrás recoger la tarjeta verde. Si te equivocas, el recipiente se "
			"vacía y tendrás que empezar de nuevo."},
		{"story_maze_note", "NO DES LA VUELTA",
			"Al final del laberinto hay una caja fuerte. Llegué hasta ella, pero no conseguí terminar mi huida. "
			"Si has llegado hasta aquí, sigue adelante. Lo que buscas está al fondo.\n\n"
			"- El último que intentó escapar."},
		// Entrada del diario que no es un papel de la escena: se anota sola al limpiar la mancha (V7.5).
		{"", "Código descubierto", detail::kCodeBody.data()},
	}};
	inline constexpr int kNoteCount = static_cast<int>(kNotes.size());
	inline constexpr int kCodeNote = 3;          // indice de la entrada del codigo
	inline constexpr int kPaperNoteCount = 3;    // papeles reales de la escena

	inline int NoteIndex(std::string_view objectId)
	{
		for (int i = 0; i < kPaperNoteCount; ++i)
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
