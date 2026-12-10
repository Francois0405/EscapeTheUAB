#pragma once
#include <string_view>

namespace game::puzzle {
inline constexpr std::string_view kKeyId = "obj_llave_puzle1";
inline constexpr std::string_view kBroomKeyId = "obj_llave_puzle3";
inline constexpr std::string_view kGreenKeycardId = "obj_keycard";
inline bool IsKey(std::string_view id) { return id == kKeyId; }
inline bool IsBroomKey(std::string_view id) { return id == kBroomKeyId; }
inline bool IsGreenKeycard(std::string_view id) { return id == kGreenKeycardId; }
inline bool IsReward(std::string_view id) { return IsKey(id) || IsBroomKey(id) || IsGreenKeycard(id); }
}
