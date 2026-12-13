#pragma once
#include <string_view>

namespace game::puzzle {
    inline constexpr std::string_view kKeyId = "obj_llave_puzle1";
    inline constexpr std::string_view kGreenKeycardId = "obj_keycard";
    inline bool IsKey(std::string_view id) { return id == kKeyId; }
    inline bool IsGreenKeycard(std::string_view id) { return id == kGreenKeycardId; }
    inline bool IsReward(std::string_view id) { return IsKey(id) || IsGreenKeycard(id); }
}
