#pragma once
#include <string_view>

namespace game::puzzle {
inline constexpr std::string_view kKeyId = "obj_llave_puzle1";
inline constexpr std::string_view kBroomKeyId = "obj_llave_puzle3";
inline constexpr std::string_view kGreenKeycardId = "obj_keycard";
inline bool IsKey(std::string_view id) { return id == kKeyId; }
inline bool IsBroomKey(std::string_view id) { return id == kBroomKeyId; }
inline bool IsGreenKeycard(std::string_view id) { return id == kGreenKeycardId; }
// Copias de las piezas 6 y 14 escondidas por el escenario: coleccionables fijos, no agarrables.
inline constexpr std::string_view kHiddenPiece6Id = "obj_pieza6_copy";
inline constexpr std::string_view kHiddenPiece14Id = "obj_pieza14_copy";
inline bool IsHiddenPiece(std::string_view id) { return id == kHiddenPiece6Id || id == kHiddenPiece14Id; }
inline bool IsReward(std::string_view id) { return IsKey(id) || IsBroomKey(id) || IsGreenKeycard(id); }
}
