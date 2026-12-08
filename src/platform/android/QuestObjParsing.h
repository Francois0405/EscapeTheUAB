#pragma once

#include <cmath>
#include <cstddef>
#include <istream>
#include <limits>
#include <string>
#include <string_view>

namespace entornvgi::platform::android::obj {

// libc++ can signal ERANGE/failbit while extracting a subnormal float.
// Parse in double first and normalize visually irrelevant tiny values to zero.
// Never discard a coordinate record: later OBJ indices refer to its position.
inline bool ReadCoordinate(std::istream& stream, float& value)
{
    double parsed = 0.0;
    if (!(stream >> parsed) || !std::isfinite(parsed) ||
        std::abs(parsed) > (std::numeric_limits<float>::max)()) return false;
    value = std::abs(parsed) < (std::numeric_limits<float>::min)()
        ? 0.0f : static_cast<float>(parsed);
    return true;
}

inline bool ReadVector3(std::istream& stream, float& x, float& y, float& z)
{
    return ReadCoordinate(stream, x) && ReadCoordinate(stream, y) && ReadCoordinate(stream, z);
}

inline bool ReadUv(std::istream& stream, float& u, float& v)
{
    if (!ReadCoordinate(stream, u)) return false;
    // OBJ permits a single texture coordinate (the omitted v defaults to 0).
    stream >> std::ws;
    if (stream.eof() || stream.peek() == '#') { v = 0.0f; return true; }
    return ReadCoordinate(stream, v);
}

inline bool ParseIndex(std::string_view token, std::size_t count, std::size_t& result)
{
    if (token.empty()) return false;
    int index = 0;
    try {
        std::size_t consumed = 0;
        index = std::stoi(std::string(token), &consumed);
        if (consumed != token.size()) return false;
    } catch (...) { return false; }
    if (index == 0) return false;
    const long long resolved = index > 0 ? static_cast<long long>(index - 1) : static_cast<long long>(count) + index;
    if (resolved < 0 || static_cast<std::size_t>(resolved) >= count) return false;
    result = static_cast<std::size_t>(resolved);
    return true;
}

inline bool ParseFaceVertex(const std::string& token, std::size_t positionCount,
    std::size_t uvCount, std::size_t normalCount, std::size_t& position,
    std::size_t& uv, std::size_t& normal)
{
    const auto first = token.find('/');
    const auto second = first == std::string::npos ? std::string::npos : token.find('/', first + 1);
    if (!ParseIndex(token.substr(0, first), positionCount, position)) return false;
    // An omitted index is NOT a reference to the first UV/normal.
    uv = normal = (std::numeric_limits<std::size_t>::max)();
    if (first != std::string::npos && second != first + 1 &&
        !ParseIndex(token.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1), uvCount, uv)) return false;
    if (second != std::string::npos && second + 1 < token.size() &&
        !ParseIndex(token.substr(second + 1), normalCount, normal)) return false;
    return second == std::string::npos || token.find('/', second + 1) == std::string::npos;
}
} // namespace entornvgi::platform::android::obj
