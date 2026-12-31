// Lists what is inside the game's archives, without unpacking anything.
#pragma once
#include <functional>
#include <string>

namespace bb {
    // Calls `file` with the folder and name of every file whose folder starts with `prefix`, all lower case with
    // backslashes. False with a reason if this is not an archive of Skyrim's kind, or it is damaged.
    bool listArchive(
        const std::string& path,
        const std::string& prefix,
        const std::function<void(const std::string& folder, const std::string& name)>& file,
        std::string& error
    );
}   // namespace bb
