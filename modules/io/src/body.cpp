#include "blenderborn/io/body.h"

#include <algorithm>
#include <map>
#include <set>

#include "blenderborn/io/hkx.h"
#include "blenderborn/core/text.h"

namespace bb {
    static std::string folderOf(const std::string& p) {
        const auto cut = p.find_last_of("\\/");
        return cut == p.npos ? "" : p.substr(0, cut);
    }

    bool BodyFiles::humanoid() const {
        const std::string p = gamePath(project.empty() ? model : project);
        return p.find("actors\\character\\") != p.npos;
    }

    std::vector<std::string> hkxReferences(const std::string& bytes) {
        std::vector<std::string> out;
        auto printable = [](char c) { return (unsigned char)c >= 32 && (unsigned char)c < 127; };

        for (size_t i = 0; i + 4 <= bytes.size(); ++i) {
            if (bytes[i] != '.' || gamePath(
                bytes.substr(
                    i,
                    4
                )
                ) != ".hkx" || (i + 4 < bytes.size() && printable(bytes[i + 4]))) {
                continue;
            }

            size_t from = i;
            while (from > 0 && printable(bytes[from - 1]) && i - from < 260) {
                --from;
            }

            const std::string name = bytes.substr(from, i + 4 - from);
            if (name.size() > 4 && std::find(out.begin(), out.end(), name) == out.end()) {
                out.push_back(name);
            }
        }

        return out;
    }

    bool findAnimationSkeleton(
        const BodyFiles& files,
        const ReadFile& read,
        Skeleton& out,
        std::string& from,
        std::string& error
    ) {
        std::string bytes, why;
        std::set<std::string> tried;

        auto attempt = [&](const std::string& path) {
            if (!tried.insert(gamePath(path)).second || !read(path, bytes)) {
                return false;
            }

            Skeleton skeleton;
            if (!readHkxSkeleton(bytes, skeleton, why)) {
                return false;
            }

            out = std::move(skeleton);
            from = path;
            return true;
        };

        auto isSkeleton = [](const std::string& n) { return gamePath(n).find("skeleton") != std::string::npos; };
        const std::string stem = files.model.size() > 4 ? files.model.substr(0, files.model.size() - 4) : "";

        // Usually skeleton.nif and skeleton.hkx sit side by side.
        if (!stem.empty() && attempt("meshes\\" + stem + ".hkx")) {
            return true;
        }

        // The way the game finds it: the project names its characters, a character names its skeleton.
        if (!files.project.empty()) {
            const std::string path = "meshes\\" + files.project, folder = folderOf(path) + "\\";
            if (std::string bytes; read(path, bytes)) {
                auto names = hkxReferences(bytes);
                for (auto& n : names) {
                    if (isSkeleton(n) && attempt(folder + n)) {
                        return true;
                    }
                }

                if (names.size() > 12) {
                    names.resize(12);
                }

                for (auto& n : names) {
                    if (std::string character; read(folder + n, character)) {
                        for (auto& s : hkxReferences(character)) {
                            if (isSkeleton(s) && attempt(folder + s)) {
                                return true;
                            }
                        }
                    }
                }
            }
        }

        // Mods keep one model per race in folders of their own and leave the shared skeleton further up.
        if (!stem.empty()) {
            const std::string file = gamePath(stem.substr(stem.find_last_of("\\/") + 1));
            std::vector<std::string> plain;
            for (const char* n : {"skeleton_female", "skeletonbeast_female", "skeleton", "skeletonbeast"}) {
                if (file.starts_with(n)) {
                    plain.push_back(n);
                }
            }

            plain.push_back(file);
            std::string folder = folderOf(files.model);
            for (int up = 0; up < 3 && !folder.empty(); ++up, folder = folderOf(folder)) {
                for (auto& n : plain) {
                    if (attempt("meshes\\" + folder + "\\" + n + ".hkx")) {
                        return true;
                    }
                }
            }
        }

        error = "No animation skeleton was found for this body (" + (files.model.empty() ? files.project : files.model)
            + "). " + (why.empty() ? "" : why + " ")
            + "You can choose its skeleton.hkx yourself in Preferences.";
        return false;
    }

    Skeleton bodyFrom(
        const std::vector<BodyNode>& live,
        const std::vector<BodyNode>& model,
        const Skeleton* rig,
        bool humanoid,
        Pose& now
    ) {
        auto named = [](const std::string& n) { return n.starts_with("NPC ") || n == "WEAPON" || n == "SHIELD"; };

        // Places for cameras, spells and carried things. Nothing is skinned to them.
        auto plumbing = [](const std::string& low) {
            if (low.empty() || low.starts_with("x_") || low.find(".nif") != low.npos) {
                return true;
            }

            for (const char* w : {"camera", "magic", "animobject", "quiver", "bone_attach", "offset"}) {
                if (low.find(w) != low.npos) {
                    return true;
                }
            }

            return false;
        };

        std::set<std::string> animated, modelled;
        if (rig) {
            for (auto& bone : rig->bones) {
                animated.insert(gamePath(bone.name));
            }
        }

        for (size_t i = 1; i < model.size(); ++i) {
            modelled.insert(gamePath(model[i].name));
        }
        enum { No,
               Yes,
               Extra };

        auto kind = [&](const std::string& name) {
            if (named(name)) {
                return Yes;
            }

            const std::string low = gamePath(name);
            if (humanoid || plumbing(low)) {
                return No;   // people have hundreds of helper nodes, and all their bones are "NPC"
            }
            if (animated.count(low)) {
                return Yes;
            }

            return modelled.count(low) ? animated.empty() ? Yes : Extra : No;   // clothes and carried things are in neither
        };

        // Bones relative to the nearest bone above. What lies between is folded in.
        auto pick = [&](const std::vector<BodyNode>& nodes) {
            Skeleton skeleton;
            std::vector<int> nearest(nodes.size(), -1);

            std::vector<Transform> fold(nodes.size());
            for (size_t i = 1; i < nodes.size(); ++i) {
                const auto& node = nodes[i];
                if (node.parent < 0 || node.parent >= int(i)) {
                    continue;
                }

                const int up = nearest[size_t(node.parent)];
                const Transform transform = fold[size_t(node.parent)] * node.local;

                const int k = kind(node.name);
                if (k == No || (k == Extra && up < 0) || skeleton.find(node.name) >= 0) {
                    nearest[i] = up;
                    fold[i] = transform;
                    continue;
                }

                Bone bone;
                bone.name = node.name;
                bone.parent = up;
                bone.rest = transform;
                bone.extra = k == Extra;
                skeleton.bones.push_back(bone);
                nearest[i] = int(skeleton.bones.size()) - 1;
            }

            return skeleton;
        };

        Skeleton out = pick(live);
        const Skeleton still = pick(model);
        now.clear();

        for (auto& bone : out.bones) {
            now.push_back(bone.rest);
            const int restIndex = still.find(bone.name);
            if (restIndex < 0) {
                continue;
            }

            const auto parentName = [](const Skeleton& skeleton, const Bone& bone) {
                return bone.parent >= 0 ? skeleton.bones[size_t(bone.parent)].name : std::string();
            };
            if (parentName(out, bone) == parentName(still, still.bones[size_t(restIndex)])) {
                bone.rest = still.bones[size_t(restIndex)].rest;
            }
        }

        return out;
    }
}   // namespace bb
