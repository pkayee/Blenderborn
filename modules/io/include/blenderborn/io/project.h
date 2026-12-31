// .bborn, Blenderborn's own project format. Byte layout and compatibility rules: docs/FILE_FORMAT.md.
#pragma once
#include <filesystem>
#include <string>

#include "blenderborn/core/document.h"

namespace bb {
    std::string timeStamp();   // "2026-12-29 11.32.05", for file names
    std::string saveProject(const Document& document);
    bool loadProject(const std::string& bytes, Document& out, std::string& error);

    // UTF-8 string to native path. All strings in this project are UTF-8, also on Windows.
    inline std::filesystem::path toPath(const std::string& text) {
        return std::filesystem::path(std::u8string(text.begin(), text.end()));
    }

    inline std::string fromPath(const std::filesystem::path& path) {
        const auto u8string = path.generic_u8string();
        return {u8string.begin(), u8string.end()};
    }   // with forward slashes

    // Whole-file helpers. writeFile goes through a temporary file, so a crash cannot truncate your work.
    bool readFile(const std::string& path, std::string& out, std::string& error);
    bool writeFile(const std::string& path, const std::string& bytes, std::string& error);
}   // namespace bb
