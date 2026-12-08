#include "src/platform/android/QuestObjParsing.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <locale>
#include <sstream>
#include <string>

namespace obj = entornvgi::platform::android::obj;

// This CPU-only test uses the same coordinate/index helpers as the renderer.
bool CheckObj(std::istream& input, const std::string& name, std::ostream& error)
{
    std::size_t positions = 0, uvs = 0, normals = 0, faces = 0, lineNumber = 0;
    std::string line;
    while (std::getline(input, line)) {
        ++lineNumber;
        std::istringstream stream(line);
        stream.imbue(std::locale::classic());
        std::string command;
        if (!(stream >> command) || command.starts_with('#')) continue;
        float x = 0, y = 0, z = 0;
        bool valid = true;
        if (command == "v" || command == "vn") {
            valid = obj::ReadVector3(stream, x, y, z);
            if (valid) ++(command == "v" ? positions : normals);
        } else if (command == "vt") {
            valid = obj::ReadUv(stream, x, y);
            if (valid) ++uvs;
        } else if (command == "f") {
            std::string token;
            std::size_t count = 0;
            while (stream >> token) {
                if (token.starts_with('#')) break;
                std::size_t pi, ti, ni;
                if (!obj::ParseFaceVertex(token, positions, uvs, normals, pi, ti, ni)) {
                    error << name << ':' << lineNumber << ": invalid face token " << token
                          << " (v/vt/vn=" << positions << '/' << uvs << '/' << normals << ")\n";
                    return false;
                }
                ++count;
            }
            valid = count >= 3;
            if (valid) ++faces;
        }
        if (!valid) {
            error << name << ':' << lineNumber << ": invalid " << command << " record\n";
            return false;
        }
    }
    if (input.bad() || faces == 0) {
        error << name << ": read error or no faces\n";
        return false;
    }
    return true;
}

int main(int argc, char** argv)
{
    // Do not use assert: checks must run in Release too.
    int failures = 0;
    auto check = [&](bool ok, const char* message) {
        if (!ok) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
    };
    float u = 0, v = 0;
    std::istringstream tiny("11.34611 6.305843E-44");
    tiny.imbue(std::locale::classic());
    check(obj::ReadUv(tiny, u, v) && std::abs(u - 11.34611f) < 1e-5f && v == 0.0f,
          "radio subnormal UV is retained");
    std::istringstream tiny2("1.055469 5.044674E-44");
    check(obj::ReadUv(tiny2, u, v) && v == 0.0f, "second subnormal UV is retained");
    std::istringstream single("0.25");
    check(obj::ReadUv(single, u, v) && u == 0.25f && v == 0.0f, "single-component UV");
    std::istringstream overflow("1e40 1");
    check(!obj::ReadUv(overflow, u, v), "overflow is rejected");
    std::istringstream invalid("nan 1");
    check(!obj::ReadUv(invalid, u, v), "non-finite coordinate is rejected");
    std::istringstream bad("0 abc");
    check(!obj::ReadUv(bad, u, v), "invalid coordinate is rejected");
    std::size_t pi, ti, ni;
    check(obj::ParseFaceVertex("-1/-2/-1", 3, 3, 1, pi, ti, ni) && pi == 2 && ti == 1 && ni == 0,
          "relative indices");
    check(!obj::ParseFaceVertex("1/4/1", 3, 3, 1, pi, ti, ni), "invalid index");
    check(!obj::ParseFaceVertex("1/2junk/1", 3, 3, 1, pi, ti, ni), "malformed index");
    check(obj::ParseFaceVertex("1//1", 3, 3, 1, pi, ti, ni) && ti >= 3 && ni == 0, "missing UV");
    check(obj::ParseFaceVertex("1", 3, 3, 1, pi, ti, ni) && ti >= 3 && ni >= 1, "missing UV and normal");
    std::istringstream triangle(
        "v 0 0 0\nv 1 0 0\nv 0 1 0\n"
        "vt 11.34611 6.305843E-44\nvt 1.055469 5.044674E-44\nvt 0 1\n"
        "vn 0 0 1\nf 1/1/1 2/2/1 3/3/1 # triangle\n");
    check(CheckObj(triangle, "radio regression", std::cerr), "complete triangle with subnormal UVs");
    std::istringstream brokenTriangle("v 0 0 0\nv 0 1 0\nv 1 0 0\nf 1 2 4\n");
    std::ostringstream diagnostics;
    check(!CheckObj(brokenTriangle, "broken", diagnostics) && diagnostics.str().find("broken:4") != std::string::npos,
          "bad face shows source line");
    if (failures != 0) return 1;
    std::cout << "Quest OBJ regression tests: 13/13 passed\n";
    // Optional real bundle smoke test, with no GPU dependency.
    // Read UTF-8 filenames from stdin to avoid shell argument-length limits.
    if (argc == 2 && std::string(argv[1]) == "--scan") {
        std::size_t count = 0, errors = 0;
        std::string path;
        while (std::getline(std::cin, path)) {
            if (path.empty()) continue;
            std::ifstream input(std::filesystem::path(std::u8string(path.begin(), path.end())));
            if (!input || !CheckObj(input, path, std::cerr)) {
                if (!input.is_open()) std::cerr << "Cannot open " << path << '\n';
                ++errors;
            }
            ++count;
        }
        std::cout << "Quest OBJ bundle: " << count - errors << '/' << count << " valid models\n";
        return count == 0 || errors != 0 ? 1 : 0;
    }
    return 0;
}
