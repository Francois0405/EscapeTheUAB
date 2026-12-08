#pragma once
#include <string_view>

namespace game::puzzle {
inline constexpr std::string_view kKeyId = "obj_llave_puzle1";
inline bool IsKey(std::string_view id) { return id == kKeyId; }
}
