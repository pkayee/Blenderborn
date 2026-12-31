// Small things to do with text. Only A to Z has a small letter here, which is enough for the names of files and records.
#pragma once
#include <cctype>
#include <string>

namespace bb {
    inline char lowered(char letter) {
        return char(std::tolower(static_cast<unsigned char>(letter)));
    }

    inline std::string lowered(std::string text) {
        for (char& letter : text) {
            letter = lowered(letter);
        }
        return text;
    }

    // As the game writes paths inside its archives.
    inline std::string gamePath(std::string path) {
        for (char& letter : path) {
            letter = letter == '/' ? '\\' : lowered(letter);
        }
        return path;
    }

    // ".hkx" for "Meshes/Actor.HKX", and nothing if there is none.
    inline std::string extensionOf(const std::string& path) {
        const size_t dot = path.find_last_of("./\\");
        const bool hasOne = dot != std::string::npos && path[dot] == '.';
        return hasOne ? lowered(path.substr(dot)) : "";
    }
}   // namespace bb
