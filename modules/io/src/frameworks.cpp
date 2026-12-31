#include "blenderborn/io/frameworks.h"

#include <cstdio>
#include <filesystem>
#include <map>
#include <sstream>

#include "blenderborn/io/json.h"
#include "blenderborn/io/project.h"
#include "blenderborn/core/text.h"

namespace fs = std::filesystem;
namespace bb {
    static std::string utf8(const fs::path& path) {
        auto u8string = path.generic_u8string();
        return {u8string.begin(), u8string.end()};
    }

    std::string AnimationEntry::label() const {
        return utf8(toPath(path).filename());
    }

    std::vector<std::pair<std::string, std::string>> parseFnisList(const std::string& text) {
        std::vector<std::pair<std::string, std::string>> out;
        std::istringstream in(text);

        for (std::string line; std::getline(in, line);) {
            if (auto c = line.find('\''); c != line.npos) {
                line.resize(c);   // ' starts a comment
            }

            std::istringstream rest(line);
            std::vector<std::string> words;
            for (std::string t; rest >> t;) {
                words.push_back(t);
            }

            // type [-options] event file.hkx [objects]. Types: b, fu, fuo, s, so, +, ofa, pa, km, ch ...
            for (size_t i = 2; i < words.size(); ++i) {
                if (lowered(words[i]).ends_with(".hkx")) {
                    out.emplace_back(words[i - 1], words[i]);
                    break;
                }
            }
        }

        return out;
    }

    // Where animations can be below a folder. Textures, sounds and the like are most of a Data folder, and looking
    // through them is most of the time a scan would take.
    static std::vector<fs::path> animationFolders(const fs::path& root) {
        std::vector<fs::path> out;
        std::error_code problem;

        auto mod = [&](const fs::path& path) {
            bool any = false;
            for (const char* sub : {"meshes/actors", "Nemesis_Engine"}) {
                if (std::error_code ignored; fs::is_directory(path / sub, ignored)) {
                    out.push_back(path / sub);
                    any = true;
                }
            }

            return any;
        };

        if (mod(root)) {
            return out;
        }
        if (fs::is_directory(root / "meshes", problem)) {
            return {root / "meshes"};
        }

        for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, problem), end;
             !problem && it != end;
             it.increment(problem)) {
            if (std::error_code ignored; it->is_directory(ignored)) {
                mod(it->path());
            }
        }

        return out.empty() ? std::vector<fs::path>{root} : out;   // some folder inside a mod
    }

    std::vector<AnimationEntry> scanAnimations(const std::string& root, size_t limit, ScanProgress* progress) {
        std::vector<AnimationEntry> out;
        std::map<std::string, std::string> fnis;   // lower-case hkx path -> event
        std::map<std::string, Json> configs;   // folder -> OAR config.json
        std::vector<fs::path> hkx;

        auto stopped = [&] { return progress && progress->stop; };
        for (auto& folder : animationFolders(toPath(root))) {
            std::error_code problem;
            fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, problem), end;

            for (; !problem && it != end && hkx.size() < limit && !stopped(); it.increment(problem)) {
                const fs::path& path = it->path();
                std::string name = lowered(utf8(path.filename())), text, error;

                if (name.ends_with(".hkx")) {
                    if (lowered(utf8(path)).find("animations") == std::string::npos) {
                        continue;
                    }

                    hkx.push_back(path);
                    if (progress) {
                        progress->found = hkx.size();
                    }
                } else if (name == "config.json") {
                    Json json;
                    if (lowered(utf8(path)).find("openanimationreplacer") != std::string::npos && readFile(
                        utf8(path),
                        text,
                        error
                        ) && Json::parse(text, json, error)) {
                        configs[utf8(path.parent_path())] = json;
                    }
                } else if (name.starts_with("fnis_") && name.find("_list.txt") != name.npos) {
                    if (readFile(utf8(path), text, error)) {
                        for (auto& [event, file] : parseFnisList(text)) {
                            fnis[lowered(utf8(path.parent_path() / toPath(file)))] = event;
                        }
                    }
                }
            }
        }

        for (auto& path : hkx) {
            if (stopped()) {
                return {};
            }

            AnimationEntry entry;
            entry.path = utf8(path);

            std::vector<std::string> parts;
            for (const auto& file : path) {
                parts.push_back(utf8(file));
            }

            auto index = [&](const char* n) {
                for (size_t i = 0; i < parts.size(); ++i) {
                    if (lowered(parts[i]) == n) {
                        return i;
                    }
                }

                return parts.size();
            };

            size_t oar = index("openanimationreplacer"), dynamicReplacer = index("dynamicanimationreplacer"),
                   nemesis = index("nemesis_engine");
            std::string file = lowered(parts.back());

            if (oar + 1 < parts.size()) {
                entry.framework = "OAR";
                entry.mod = parts[oar + 1];

                // The nearest folder with a config.json is the submod, the one above it the replacer mod.
                for (fs::path file = path.parent_path();
                     file.has_parent_path() && lowered(utf8(file.filename())) != "openanimationreplacer";
                     file = file.parent_path()) {
                    auto config = configs.find(utf8(file));
                    if (config == configs.end()) {
                        continue;
                    }

                    bool isMod = lowered(utf8(file.parent_path().filename())) == "openanimationreplacer";
                    if (isMod) {
                        entry.mod = config->second["name"].asText(entry.mod);
                    } else if (entry.submod.empty()) {
                        entry.submod = config->second["name"].asText(utf8(file.filename()));
                        entry.priority = config->second["priority"].asInteger();
                    }
                }
            } else if (dynamicReplacer + 2 < parts.size()) {
                entry.framework = "DAR";
                entry.mod = parts[dynamicReplacer + 1];
                entry.submod = parts[dynamicReplacer + 2];

                entry.priority = std::atoi(parts[dynamicReplacer + 2].c_str());
            } else if (nemesis < parts.size()) {
                entry.framework = "Nemesis";
                entry.mod = nemesis + 2 < parts.size() ? parts[nemesis + 2] : "";
            } else if (auto f = fnis.find(lowered(entry.path)); f != fnis.end()) {
                entry.framework = "FNIS";
                entry.event = f->second;
                entry.mod = parts[parts.size() - 2];
            } else {
                entry.framework = file.starts_with("mco_") ? "MCO" : "Vanilla";
                entry.mod = parts.size() > 1 ? parts[parts.size() - 2] : "";
            }

            // MCO clips are usually delivered through OAR. Keep the framework, note the moveset.
            if (entry.event.empty() && file.starts_with("mco_")) {
                entry.event = "MCO attack";
            }

            out.push_back(entry);
        }

        std::sort(
            out.begin(),
            out.end(),
            [](auto& a, auto& b) {
                return std::tie(a.framework, a.mod, a.submod, a.path) < std::tie(b.framework, b.mod, b.submod, b.path);
            }
        );

        return out;
    }

    // One line per animation, fields apart by tabs.
    static constexpr const char* kLibraryHeader = "Blenderborn animation library 1";
    bool saveLibrary(const std::string& file, const std::string& root, const std::vector<AnimationEntry>& library) {
        std::string text = std::string(kLibraryHeader) + "\t" + root + "\n", error;
        auto field = [&](const std::string& s, char end) {
            for (char c : s) {
                text += c == '\t' || c == '\n' || c == '\r' ? ' ' : c;
            }
            text += end;
        };

        for (auto& entry : library) {
            field(entry.path, '\t');
            field(entry.framework, '\t');
            field(entry.mod, '\t');
            field(entry.submod, '\t');
            field(
                entry.event,
                '\t'
            );

            field(std::to_string(entry.priority), '\n');
        }

        return writeFile(file, text, error);
    }

    bool loadLibrary(const std::string& file, const std::string& root, std::vector<AnimationEntry>& library) {
        std::string in, error;
        library.clear();
        if (!readFile(file, in, error)) {
            return false;
        }

        size_t at = in.find('\n');
        if (at == in.npos || in.compare(0, at, std::string(kLibraryHeader) + "\t" + root) != 0) {
            return false;
        }

        for (++at; at < in.size();) {
            size_t end = in.find('\n', at);
            if (end == in.npos) {
                break;   // cut short while being written
            }

            std::string fields[6];
            size_t count = 0;
            for (size_t i = at; i < end && count < 6; ++count) {
                size_t t = std::min(in.find('\t', i), end);
                fields[count] = in.substr(i, t - i);
                i = t + 1;
            }

            at = end + 1;
            if (fields[0].empty() || count < 6) {
                continue;
            }

            AnimationEntry entry;
            entry.path = fields[0];
            entry.framework = fields[1];
            entry.mod = fields[2];
            entry.submod = fields[3];
            entry.event = fields[4];

            entry.priority = std::atoi(fields[5].c_str());
            library.push_back(std::move(entry));
        }

        return !library.empty();
    }

    std::vector<std::string> checkEvents(const Document& document) {
        std::vector<std::string> warnings;
        auto first = [&](const char* n) {
            for (auto& marker : document.markers) {
                if (marker.kind == MarkerKind::Event && lowered(marker.text) == n) {
                    return marker.frame;
                }
            }

            return -1.f;
        };

        auto pair = [&](const char* open, const char* close, const char* what) {
            float opens = first(lowered(open).c_str()), closes = first(lowered(close).c_str());
            if (opens >= 0 && closes < 0) {
                warnings.push_back(std::string(what) + " opens but never closes. Add " + close + ".");
            }
            if (closes >= 0 && opens < 0) {
                warnings.push_back(std::string(what) + " closes but never opens. Add " + open + ".");
            }
            if (opens >= 0 && closes >= 0 && closes <= opens) {
                warnings.push_back(std::string(what) + " closes before it opens.");
            }
        };

        pair("MCO_WinOpen", "MCO_WinClose", "The attack combo window");
        pair("MCO_PowerWinOpen", "MCO_PowerWinClose", "The power attack combo window");

        float hit = first("hitframe"), swing = first("weaponswing"), window = first("mco_winopen");
        if (lowered(document.name).starts_with("mco_")) {
            if (hit < 0) {
                warnings.push_back(
                    "No HitFrame event, so this attack may not deal damage unless Precision supplies its own."
                );
            }

            if (first("mco_recovery") < 0) {
                warnings.push_back("No MCO_Recovery event, so the player is locked in until the clip ends.");
            }
        }

        if (hit >= 0 && swing > hit) {
            warnings.push_back("weaponSwing comes after HitFrame.");
        }
        if (hit >= 0 && window >= 0 && window < hit) {
            warnings.push_back("The combo window opens before the hit lands.");
        }

        for (auto& marker : document.markers) {
            if (marker.kind == MarkerKind::Event && (marker.frame < document.start || marker.frame > document.end)) {
                warnings.push_back(
                    "Event \"" + marker.text
                    + "\" is outside the frame range and will not be exported."
                );
            }
        }

        return warnings;
    }

    static bool safeName(const std::string& s) {
        return !s.empty() && s != "." && s != ".." && s.find_first_of("/\\:*?\"<>|") == s.npos && s.back() != '.'
               && s.back() != ' ';
    }

    bool exportPackage(
        const Document& document,
        const Skeleton& gameSkeleton,
        const ExportOptions& options,
        const std::string& folder,
        std::vector<std::string>& written,
        std::string& error
    ) {
        if (!safeName(document.name) || !safeName(options.modName) || !safeName(options.submodName)) {
            error = "Animation, mod and submod names must work as Windows folder names.";
            return false;
        }

        SampledClip clip = sampleDocument(document, gameSkeleton);
        if (options.rootMotion && !clip.frames.empty()) {
            Vec3 origin = clip.frames[0][0].translation;
            std::vector<Marker> motion;
            auto format = [](Vec3 v) {
                char b[96];
                std::snprintf(b, sizeof b, "animmotion %.4f %.4f %.4f", v.x, v.y, v.z);
                return std::string(b);
            };

            for (size_t f = 0; f < clip.frames.size(); ++f) {
                Vec3 v = clip.frames[f][0].translation - origin;
                if (f && (f % 2 == 0 || f + 1 == clip.frames.size())) {
                    motion.push_back({float(f), format(v), MarkerKind::Event});
                }
                clip.frames[f][0].translation = origin;
            }

            clip.events.insert(clip.events.end(), motion.begin(), motion.end());
            std::stable_sort(
                clip.events.begin(),
                clip.events.end(),
                [](auto& a, auto& b) {
                    return a.frame < b.frame;
                }
            );
        }

        std::string hkx;
        if (!writeHkxAnimation(clip, options.target, hkx, error)) {
            return false;
        }

        fs::path path = toPath(folder), file = path;
        std::vector<std::pair<fs::path, std::string>> files;
        if (options.kind != PackageKind::Loose) {
            path = path / "meshes" / "actors" / "character" / "animations";
        }

        if (options.kind == PackageKind::OAR) {
            fs::path mod = path / "OpenAnimationReplacer" / toPath(options.modName);
            file = mod / toPath(options.submodName);
            files.push_back(
                {mod / "config.json",
                 Json::object().set("name", options.modName).set("author", document.author).set(
                     "description",
                     "Exported from Blenderborn"
                 ).dump(true)}
            );

            Json json = Json::array();
            if (options.playerOnly) {
                json.push(
                    Json::object().set("condition", "IsActorBase").set(
                        "requiredVersion",
                        "1.0.0.0"
                    ).set(
                        "Actor base",
                        Json::object().set("pluginName", "Skyrim.esm").set("formID", "7")
                    )
                );
            }

            files.push_back(
                {file / "config.json",
                 Json::object().set("name", options.submodName).set("description", "").set(
                     "priority",
                     options.priority
                 ).set("interruptible", false).set("conditions", json).dump(true)}
            );
        } else if (options.kind == PackageKind::FNIS) {
            file = path / toPath(options.modName);

            // "b" is a basic looping idle; "-a" marks one that plays once.
            files.push_back(
                {file / toPath("FNIS_" + options.modName + "_List.txt"),
                 std::string("Version V1.0\r\n") + (document.loop ? "b " : "b -a ") + document.name + " "
                 + document.name
                 + ".hkx\r\n"}
            );

            if (document.name.find(' ') != document.name.npos) {
                error = "FNIS and Nemesis lists cannot hold names with spaces. Rename the animation.";
                return false;
            }
        }

        files.push_back({file / toPath(document.name + ".hkx"), hkx});
        for (auto& [p, body] : files) {
            if (!writeFile(utf8(p), body, error)) {
                return false;
            }
            written.push_back(utf8(p));
        }

        return true;
    }
}   // namespace bb
