// The layout: a header, one record per folder, then per folder its name and a record per file, then all file names.
#include "blenderborn/io/bsa.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

#include "blenderborn/io/project.h"
#include "blenderborn/core/text.h"

namespace bb {
    bool listArchive(
        const std::string& path,
        const std::string& prefix,
        const std::function<void(const std::string&, const std::string&)>& file,
        std::string& error
    ) {
        std::ifstream in(toPath(path), std::ios::binary);
        if (!in) {
            error = "Could not open " + path;
            return false;
        }

        auto damaged = [&] { error = path + " is damaged."; return false; };
        uint32_t header[9] = {};
        if (!in.read(reinterpret_cast<char*>(header), sizeof header) || std::memcmp(header, "BSA\0", 4)) {
            error = path + " is not an archive.";
            return false;
        }

        const uint32_t version = header[1], flags = header[3], folders = header[4], files = header[5],
                       namesLength = header[7];
        if (version != 104 && version != 105) {
            error = path + " has version " + std::to_string(version) + ", which is not Skyrim's.";
            return false;
        }

        if ((flags & 3) != 3) {
            error = path + " holds no names.";
            return false;
        }

        if (folders > 1000000 || files > 10000000 || namesLength > (512u << 20)) {
            return damaged();
        }

        const size_t record = version == 105 ? 24 : 16;
        in.seekg(std::streamoff(header[2]));

        std::string recs(folders * record, '\0');
        if (!in.read(recs.data(), std::streamsize(recs.size()))) {
            return damaged();
        }

        struct Folder {
            std::string name;
            uint32_t count;
        };

        std::vector<Folder> all;
        bool any = false;

        uint64_t total = 0;
        for (uint32_t i = 0; i < folders; ++i) {
            Folder folder;
            std::memcpy(&folder.count, recs.data() + i * record + 8, 4);

            unsigned char n = 0;
            if ((total += folder.count) > files || !in.read(reinterpret_cast<char*>(&n), 1)) {
                return damaged();
            }

            folder.name.resize(n);
            if (!in.read(folder.name.data(), n)) {
                return damaged();
            }
            while (!folder.name.empty() && !folder.name.back()) {
                folder.name.pop_back();
            }

            folder.name = gamePath(std::move(folder.name));

            any |= folder.name.starts_with(prefix);
            in.seekg(std::streamoff(folder.count) * 16, std::ios::cur);
            all.push_back(std::move(folder));
        }

        if (!any) {
            return true;   // most archives have nothing of the kind, so do not even read their names
        }

        std::string names(namesLength, '\0');
        if (!in.read(names.data(), std::streamsize(names.size()))) {
            return damaged();
        }

        size_t at = 0;
        for (auto& folder : all) {
            const bool wanted = folder.name.starts_with(prefix);
            for (uint32_t i = 0; i < folder.count; ++i) {
                const size_t end = names.find('\0', at);
                if (end == names.npos) {
                    return damaged();
                }

                if (wanted) {
                    std::string n = lowered(names.substr(at, end - at));
                    file(folder.name, n);
                }

                at = end + 1;
            }
        }

        return true;
    }
}   // namespace bb
