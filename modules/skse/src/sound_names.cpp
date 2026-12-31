#include "pch.h"

#include "sound_names.h"

#include <chrono>
#include <filesystem>
#include <thread>

#include "blenderborn/io/bsa.h"
#include "blenderborn/io/project.h"
#include "blenderborn/core/text.h"

namespace bb {
    void SoundNames::prepare() {
        if (!begun_.exchange(true)) {
            std::thread([this] { read(); ready_ = true; }).detach();
        }
    }

    void SoundNames::read() {
        namespace fs = std::filesystem;
        const auto began = std::chrono::steady_clock::now();
        std::size_t archives = 0;

        auto add = [&](const std::string& folder, const std::string& name) {
            const auto dot = name.rfind('.');
            const std::string kind = dot == name.npos ? "" : name.substr(dot);
            if (kind != ".wav" && kind != ".xwm" && kind != ".fuz") {
                return;
            }
            if (folders_.empty() || folders_.back() != folder) {
                folders_.push_back(folder);
            }

            // The number is made by the game's own function, so it is right whatever the rules are.
            RE::BSResource::ID id;
            id.GenerateFromPath((folder + "\\" + name).c_str());
            all_.push_back(
                {std::uint64_t(id.dir) << 32 | id.file, std::uint32_t(folders_.size() - 1),
                        std::uint32_t(names_.size())}
            );

            names_ += name;
            names_ += '\0';
        };

        std::error_code problem;
        for (fs::directory_iterator it("Data", problem), end; !problem && it != end; it.increment(problem)) {
            std::string kind = lowered(fromPath(it->path().extension()));

            std::string error;
            if (kind == ".bsa" && ++archives && !listArchive(fromPath(it->path()), "sound\\", add, error)) {
                SKSE::log::warn("{}", error);
            }
        }

        problem.clear();
        std::vector<std::string> folders{"sound"};

        while (!folders.empty()) {
            const std::string folder = folders.back();
            folders.pop_back();

            std::string disk = "Data/" + folder;
            for (char& c : disk) {
                if (c == '\\') {
                    c = '/';
                }
            }

            std::error_code ignored;
            for (fs::directory_iterator it(toPath(disk), ignored), end; !ignored && it != end; it.increment(ignored)) {
                std::string name = lowered(fromPath(it->path().filename()));

                std::error_code ignored;
                if (it->is_directory(ignored)) {
                    folders.push_back(folder + "\\" + name);
                } else {
                    add(folder, name);
                }
            }
        }

        std::stable_sort(all_.begin(), all_.end(), [](auto& a, auto& b) { return a.id < b.id; });
        all_.shrink_to_fit();
        names_.shrink_to_fit();

        SKSE::log::info(
            "Names of {} sounds, from {} archives and loose files, in {:.1f} s.",
            all_.size(),
            archives,
            std::chrono::duration<float>(std::chrono::steady_clock::now() - began).count()
        );
    }

    std::string SoundNames::path(std::uint64_t id) const {
        const auto found = std::lower_bound(
            all_.begin(),
            all_.end(),
            id,
            [](auto& e, std::uint64_t v) {
                return e.id < v;
            }
        );

        return found == all_.end()
               || found->id != id ? std::string() : folders_[found->folder] + "\\" + (names_.c_str() + found->name);
    }
}   // namespace bb
