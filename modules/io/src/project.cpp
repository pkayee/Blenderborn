#include "blenderborn/io/project.h"

#include <array>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "blenderborn/io/json.h"

namespace bb {
    namespace {
        constexpr char kMagic[8] = {'B', 'B', 'O', 'R', 'N', '\r', '\n', 0x1A};   // detects text-mode damage
        constexpr uint32_t kContainer = 1;

        uint32_t crc32(const char* data, size_t size) {
            static const auto table = [] {
                std::array<uint32_t, 256> table{};
                for (uint32_t i = 0; i < 256; ++i) {
                    uint32_t c = i;
                    for (int k = 0; k < 8; ++k) {
                        c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                    }
                    table[i] = c;
                }

                return table;
            }();

            uint32_t c = ~0u;
            for (size_t i = 0; i < size; ++i) {
                c = table[(c ^ uint8_t(data[i])) & 255] ^ (c >> 8);
            }

            return ~c;
        }

        void put32(std::string& o, uint32_t v) {
            for (int i = 0; i < 4; ++i) {
                o += char(v >> (8 * i));
            }
        }

        uint32_t get32(const std::string& s, size_t p) {
            uint32_t v = 0;
            for (int i = 0; i < 4; ++i) {
                v |= uint32_t(uint8_t(s[p + i])) << (8 * i);
            }
            return v;
        }

        void chunk(std::string& o, const std::string& tag, const std::string& body) {
            o += tag;
            put32(o, uint32_t(body.size()));
            o += body;
            put32(o, crc32(body.data(), body.size()));
        }

        Json vector(Vec3 v) {
            return Json::array().push(v.x).push(v.y).push(v.z);
        }

        Vec3 vector(const Json& json, Vec3 d = {}) {
            return {json.at(0).asFloat(d.x), json.at(1).asFloat(d.y), json.at(2).asFloat(d.z)};
        }

        Json transform(const Transform& transform) {
            Json json =
                Json::array().push(transform.rotation.w).push(transform.rotation.x).push(transform.rotation.y).push(
                    transform.rotation.z
                );

            return Json::object().set("t", vector(transform.translation)).set("r", json).set(
                "s",
                vector(transform.scale)
            );
        }

        Transform transform(const Json& json) {
            const Json& item = json["r"];
            Quat rotation{item.at(0).asFloat(1), item.at(1).asFloat(), item.at(2).asFloat(), item.at(3).asFloat()};

            // Only what somebody typed wrong. Rounding the rest again would change a film by opening it.
            const bool isUnit = std::fabs(dot(rotation, rotation) - 1) < 1e-4f;
            if (!isUnit) {
                rotation = normalize(rotation);
            }

            return {vector(json["t"]), rotation, vector(json["s"], {1, 1, 1})};
        }

        // Enums are stored as words, so reordering an enum in code can never change what a file means.
        template <class T, size_t N>
        T pick(const char* const (&names)[N], const Json& json, T fallback) {
            for (size_t i = 0; i < N; ++i) {
                if (json.asText() == names[i]) {
                    return T(i);
                }
            }

            return fallback;
        }

        const char* const kInterpolation[] = {"constant", "linear", "bezier"};
        const char* const kHandle[] = {"auto", "free"};
        const char* const kShape[] = {"box", "plane", "sphere", "cylinder", "mesh", "model", "light", "rope"};
        const char* const kMarker[] = {"note", "event", "weather"};
        const char* const kVfx[] = {"fire", "frost", "shock", "heal", "ward", "slash", "shout"};
        // SNDF holds a name's length, the name, then the file exactly as it was. Audio in JSON would be a third larger.
        std::string soundChunk(const std::string& name, const std::string& bytes) {
            std::string o;
            put32(o, uint32_t(name.size()));
            return o + name + bytes;
        }

        Json bonesJson(const Skeleton& skeleton) {
            Json bones = Json::array();
            for (auto& bone : skeleton.bones) {
                Json json = Json::object().set("name", bone.name).set(
                    "parent",
                    bone.parent < 0 ? "" : skeleton.bones[size_t(bone.parent)].name
                ).set("rest", transform(bone.rest));

                if (bone.extra) {
                    json.set("extra", true);
                }

                bones.push(json);
            }

            return bones;
        }

        std::vector<Bone> bonesFrom(const Json& json) {
            Skeleton skeleton;
            for (auto& item : json.items()) {
                Bone bone;
                bone.name = item["name"].asText();
                bone.rest = transform(item["rest"]);
                bone.extra = item["extra"].asBool();
                bone.parent = item["parent"].asText().empty() ? -1 : skeleton.find(item["parent"].asText());
                skeleton.bones.push_back(bone);
            }

            return skeleton.bones;
        }

        // Long recordings have millions of keys. As text those take a minute to write and hundreds of megabytes, so above
        // kPackFrom keys go to the KEYS chunk instead, one block per track. The layout is in docs/FILE_FORMAT.md.
        constexpr size_t kPackFrom = 50000;
        struct Packed {
            std::string bytes;
            uint32_t blocks = 0;
        };
        void putFloat(std::string& o, float v) {
            uint32_t u;
            std::memcpy(&u, &v, 4);
            put32(o, u);
        }

        enum KeyLayout : uint8_t { Full = 0,
                                   Straight = 1,
                                   Smooth = 2,
                                   SameFrames = 16 };
        KeyLayout layoutOf(const std::vector<Key>& keys) {
            bool straight = true, smooth = true;
            for (size_t i = 0; i < keys.size(); ++i) {
                straight &= keys[i].interpolation == Interpolation::Linear && keys[i].handle == Handle::Auto;
                smooth &= keys[i].interpolation == Interpolation::Bezier && keys[i].handle == Handle::Free;
                if (!smooth) {
                    continue;
                }

                // Handles a third of the way to the next key, along one line: a single number says it all.
                const float l = i ? (keys[i].frame - keys[i - 1].frame) / 3 : 1,
                            r = i + 1 < keys.size() ? (keys[i + 1].frame - keys[i].frame) / 3 : 1;
                smooth &= std::fabs(keys[i].leftX + l) < 1e-4f * l && std::fabs(keys[i].rightX - r) < 1e-4f * r
                    && std::fabs(-keys[i].leftY / l - keys[i].rightY / r) < 1e-6f;
            }

            return straight ? Straight : smooth ? Smooth
                   : Full;
        }

        void pack(Packed& to, const Track& track) {
            std::string out;
            const std::vector<Key>* last = nullptr;

            for (auto& curve : track.curves) {
                put32(out, uint32_t(curve.keys.size()));
                if (curve.keys.empty()) {
                    continue;
                }

                const KeyLayout kind = layoutOf(curve.keys);
                const bool same = last && last->size() == curve.keys.size() && std::equal(
                    last->begin(),
                    last->end(),
                    curve.keys.begin(),
                    [](auto& a, auto& b) { return a.frame == b.frame; });

                out += char(kind | (same ? SameFrames : 0));
                if (!same) {
                    for (auto& key : curve.keys) {
                        putFloat(out, key.frame);
                    }
                }

                for (size_t i = 0; i < curve.keys.size(); ++i) {
                    const Key& key = curve.keys[i];
                    putFloat(out, key.value);
                    if (kind == Smooth) {
                        putFloat(out, key.rightY / key.rightX);
                    }

                    if (kind == Full) {
                        out += char(key.interpolation);
                        out += char(key.handle);
                        for (float v : {key.leftX, key.leftY, key.rightX, key.rightY}) {
                            putFloat(out, v);
                        }
                    }
                }

                last = &curve.keys;
            }

            put32(
                to.bytes,
                uint32_t(out.size())
            );

            to.bytes += out;
            ++to.blocks;
        }

        bool unpack(const std::string& bytes, size_t at, size_t end, Track& track) {
            auto left = [&](size_t n) { return end - at >= n; };
            auto number = [&] {
                const uint32_t u = get32(bytes, at); float v; std::memcpy(&v, &u, 4); at += 4;
                return std::isfinite(v) ? v : 0.f;
            };

            const std::vector<Key>* last = nullptr;
            for (auto& curve : track.curves) {
                if (!left(4)) {
                    return false;
                }

                const uint32_t count = get32(bytes, at);
                at += 4;
                if (!count) {
                    continue;
                }
                if (!left(1)) {
                    return false;
                }

                const int kind = uint8_t(bytes[at]) & 15;
                const bool same = uint8_t(bytes[at++]) & SameFrames;

                const size_t each = (same ? 0 : 4) + 4 + (kind == Smooth ? 4 : kind == Full ? 18
                                                          : 0);
                if (kind > Smooth || (same && (!last || last->size() != count)) || (end - at) / each < count) {
                    return false;
                }

                curve.keys.resize(count);
                for (uint32_t i = 0; i < count; ++i) {
                    curve.keys[i].frame = same ? (*last)[i].frame : number();
                }

                for (uint32_t i = 0; i < count; ++i) {
                    Key& key = curve.keys[i];
                    key.value = number();
                    if (kind == Straight) {
                        key.interpolation = Interpolation::Linear;
                    }

                    if (kind == Smooth) {
                        const float slope = number(), l = i ? (key.frame - curve.keys[i - 1].frame) / 3 : 1,
                                    r = i + 1 < count ? (curve.keys[i + 1].frame - key.frame) / 3 : 1;
                        key.handle = Handle::Free;
                        key.leftX = -l;
                        key.leftY = -l * slope;
                        key.rightX = r;
                        key.rightY = r * slope;
                    }

                    if (kind == Full) {
                        key.interpolation = Interpolation(std::min<int>(uint8_t(bytes[at]), 2));

                        key.handle = Handle(
                            std::min<int>(
                                uint8_t(bytes[at + 1]),
                                1
                            )
                        );

                        at += 2;
                        key.leftX = number();
                        key.leftY = number();
                        key.rightX = number();
                        key.rightY = number();
                    }
                }

                last = &curve.keys;
            }

            for (auto& curve : track.curves) {
                if (!std::is_sorted(
                    curve.keys.begin(),
                    curve.keys.end(),
                    [](auto& x, auto& y) {
                        return x.frame <= y.frame;
                    }
                    ) || (!curve.keys.empty() && curve.keys[0].handle == Handle::Auto)) {
                    curve.sortAndMerge();
                }
            }

            return true;
        }

        Json tracksJson(const std::vector<Track>& list, Packed* packed) {
            Json tracks = Json::array();
            for (auto& track : list) {
                if (packed) {
                    tracks.push(
                        Json::object().set("target", track.target).set(
                            "kind",
                            track.isShape ? "shape" : "bone"
                        ).set(
                            "packed",
                            int(packed->blocks)
                        )
                    );

                    pack(*packed, track);
                    continue;
                }

                Json curves = Json::object();
                for (int channel = 0; channel < ChannelCount; ++channel) {
                    if (track.curves[channel].keys.empty()) {
                        continue;
                    }

                    Json keys = Json::array();
                    for (auto& key : track.curves[channel].keys) {
                        Json row =
                            Json::array().push(key.frame).push(key.value).push(
                                kInterpolation[int(key.interpolation)]
                            ).push(
                                kHandle[int(key.handle)]
                            );

                        if (key.handle == Handle::Free) {
                            row.push(key.leftX).push(key.leftY).push(key.rightX).push(key.rightY);
                        }

                        keys.push(row);
                    }

                    curves.set(kChannelNames[channel], keys);
                }

                tracks.push(
                    Json::object().set("target", track.target).set(
                        "kind",
                        track.isShape ? "shape" : "bone"
                    ).set(
                        "curves",
                        curves
                    )
                );
            }

            return tracks;
        }

        std::vector<Track> tracksFrom(
            const Json& json,
            const std::string& packed,
            const std::vector<std::pair<size_t, size_t>>& blocks,
            bool& damaged
        ) {
            std::vector<Track> out;
            for (auto& item : json.items()) {
                Track track;
                track.target = item["target"].asText();
                track.isShape = item["kind"].asText() == "shape";

                if (!item["packed"].isNull()) {
                    const size_t n = size_t(item["packed"].asInteger(-1));
                    if (n >= blocks.size() || !unpack(packed, blocks[n].first, blocks[n].second, track)) {
                        damaged = true;
                    } else {
                        out.push_back(std::move(track));
                    }
                    continue;
                }

                for (int channel = 0; channel < ChannelCount; ++channel) {
                    for (auto& fields : item["curves"][kChannelNames[channel]].items()) {
                        Key key;
                        key.frame = fields.at(0).asFloat();
                        key.value = fields.at(1).asFloat();
                        key.interpolation = pick(kInterpolation, fields.at(2), Interpolation::Bezier);

                        key.handle = pick(
                            kHandle,
                            fields.at(3),
                            Handle::Auto
                        );

                        key.leftX = fields.at(4).asFloat(-1);
                        key.leftY = fields.at(5).asFloat();
                        key.rightX = fields.at(6).asFloat(1);
                        key.rightY = fields.at(7).asFloat();
                        track.curves[channel].keys.push_back(key);
                    }

                    track.curves[channel].sortAndMerge();
                }

                out.push_back(track);
            }

            return out;
        }
    }   // namespace

    std::string timeStamp() {
        const std::time_t now = std::time(nullptr);
        std::tm parts{};
#ifdef _WIN32
        localtime_s(&parts, &now);
#else
        localtime_r(&now, &parts);
#endif
        char b[32];
        std::strftime(b, sizeof b, "%Y-%m-%d %H.%M.%S", &parts);
        return b;
    }

    std::string saveProject(const Document& document) {
        std::string out(kMagic, 8);
        put32(out, kContainer);
        Json info = Json::object().set("name", document.name).set("author", document.author).set("fps", document.fps);
        info.set("start", document.start).set("end", document.end).set("loop", document.loop).set(
            "generator",
            "Blenderborn 0.3"
        );

        chunk(out, "INFO", info.dump(true));

        size_t keys = 0;
        auto count = [&](const std::vector<Track>& list) {
            for (auto& track : list) {
                for (auto& c : track.curves) {
                    keys += c.keys.size();
                }
            }
        };

        count(document.tracks);
        for (auto& member : document.cast) {
            count(member.tracks);
        }

        Packed store, * packed = keys > kPackFrom ? &store : nullptr;

        Json bones = bonesJson(document.skeleton);
        chunk(out, "SKEL", Json::object().set("name", document.skeleton.name).set("bones", bones).dump(true));

        if (!document.cast.empty()) {
            Json cast = Json::array();
            for (size_t i = 0; i < document.cast.size(); ++i) {
                Json json = Json::object().set("name", document.cast[i].name).set("ref", document.cast[i].ref).set(
                    "person",
                    document.cast[i].person
                );

                if (int(i) != document.activeCast) {   // the active actor is in SKEL and ANIM
                    json.set("skeleton", document.cast[i].skeleton.name).set(
                        "bones",
                        bonesJson(document.cast[i].skeleton)
                    ).set(
                        "tracks",
                        tracksJson(document.cast[i].tracks, packed)
                    );
                }

                cast.push(json);
            }

            chunk(
                out,
                "CAST",
                Json::object().set("active", document.activeCast).set("place", document.stageName).set(
                    "area",
                    document.stagePlace
                ).set(
                    "origin",
                    vector(document.stageOrigin)
                ).set("heading", document.stageHeading).set("portable", document.portable).set(
                    "members",
                    cast
                ).dump(true)
            );
        }

        chunk(out, "ANIM", Json::object().set("tracks", tracksJson(document.tracks, packed)).dump(true));
        if (packed) {
            chunk(out, "KEYS", store.bytes);
        }

        Json shapes = Json::array();
        for (auto& shape : document.shapes) {
            Json json = Json::object().set("name", shape.name).set("kind", kShape[int(shape.kind)]).set(
                "base",
                transform(shape.base)
            );

            json.set("color", vector(shape.color)).set("attach", shape.attachBone).set("visible", shape.visible);
            json.set("actor", shape.attachActor).set("model", shape.model).set("intensity", shape.intensity);
            if (shape.kind == ShapeKind::Rope) {
                json.set("ropeActor", shape.ropeActor).set("ropeBone", shape.ropeBone);
            }
            if (length(shape.high - shape.low) > 0) {
                json.set("lo", vector(shape.low)).set("hi", vector(shape.high));
            }

            if (shape.mesh) {
                Json item = Json::array(), effects = Json::array();
                for (auto& v : shape.mesh->positions) {
                    item.push(v.x).push(v.y).push(v.z);
                }
                for (auto i : shape.mesh->indices) {
                    effects.push(int(i));
                }

                json.set("positions", item).set("indices", effects);
            }

            shapes.push(json);
        }

        chunk(out, "SHAP", Json::object().set("shapes", shapes).dump(true));

        Json marks = Json::array(), json = Json::array(), cams = Json::array();
        for (auto& marker : document.markers) {
            Json item = Json::object().set("frame", marker.frame).set("text", marker.text).set(
                "kind",
                kMarker[int(marker.kind)]
            );

            if (!marker.source.empty()) {
                item.set("source", marker.source);
            }

            marks.push(item);
        }

        for (auto& effect : document.vfx) {
            json.push(
                Json::object().set("frame", effect.frame).set("duration", effect.duration).set(
                    "kind",
                    kVfx[int(effect.kind)]
                ).set(
                    "bone",
                    effect.bone
                ).set("source", effect.source).set("scale", effect.scale).set("name", effect.name).set(
                    "actor",
                    effect.actor
                ).set(
                    "muted",
                    effect.muted
                )
            );
        }

        for (auto& cameraKey : document.camera) {
            cams.push(
                Json::object().set("frame", cameraKey.frame).set("target", vector(cameraKey.camera.target)).set(
                    "yaw",
                    cameraKey.camera.yaw
                ).set(
                    "pitch",
                    cameraKey.camera.pitch
                ).set("distance", cameraKey.camera.distance).set("fov", cameraKey.camera.fov).set(
                    "shake",
                    cameraKey.camera.shake
                ).set(
                    "roll",
                    cameraKey.camera.roll
                ).set("cut", cameraKey.cut).set("straight", cameraKey.straight)
            );
        }

        chunk(out, "TIME", Json::object().set("markers", marks).set("vfx", json).set("camera", cams).dump(true));
        if (!document.sounds.empty()) {
            Json cues = Json::array();
            for (auto& cue : document.sounds) {
                cues.push(
                    Json::object().set("frame", cue.frame).set("file", cue.file).set("text", cue.text).set(
                        "actor",
                        cue.actor
                    ).set("volume", cue.volume).set("skip", cue.skip).set("length", cue.length).set(
                        "fadeIn",
                        cue.fadeIn
                    ).set(
                        "fadeOut",
                        cue.fadeOut
                    ).set("lips", cue.lips).set("muted", cue.muted)
                );
            }

            chunk(out, "SOND", Json::object().set("sounds", cues).dump(true));
            for (auto& [name, f] : document.soundFiles) {
                if (f.bytes && std::any_of(
                    document.sounds.begin(),
                    document.sounds.end(),
                    [&n = name](auto& c) {
                        return c.file == n;
                    }
                    )) {
                    chunk(out, "SNDF", soundChunk(name, *f.bytes));
                }
            }
        }

        if (!document.addonData.empty()) {
            Json all = Json::object();
            for (auto& [id, data] : document.addonData) {
                Json one = Json::object();
                for (auto& [k, v] : data) {
                    one.set(k, v);
                }
                all.set(id, one);
            }

            chunk(out, "ADDN", all.dump(true));
        }

        for (auto& u : document.unknownChunks) {
            chunk(out, u.first, u.second);
        }

        return out;
    }

    bool loadProject(const std::string& bytes, Document& out, std::string& error) {
        if (bytes.size() < 12 || std::memcmp(bytes.data(), kMagic, 8)) {
            error = "This is not a Blenderborn project file.";
            return false;
        }

        if (get32(bytes, 8) > kContainer) {
            error = "This project uses a newer container layout. Update Blenderborn to open it.";
            return false;
        }

        Document document;
        document.skeleton = {};
        bool gotSkeleton = false, damaged = false;
        size_t at = 12;

        // The packed keys come last, so find them first.
        std::string packed;
        std::vector<std::pair<size_t, size_t>> blocks;

        for (size_t ahead = 12; ahead < bytes.size() && bytes.size() - ahead >= 12;) {
            const size_t length = get32(bytes, ahead + 4);
            if (length > bytes.size() - ahead - 12) {
                break;   // reported below
            }

            if (bytes.compare(ahead, 4, "KEYS") == 0) {
                packed = bytes.substr(ahead + 8, length);
                for (size_t start = 0; start < length;) {
                    const size_t size = length - start >= 4 ? get32(packed, start) : length;
                    if (length - start < 4 || size > length - start - 4) {
                        error = "Chunk KEYS is damaged.";
                        return false;
                    }

                    blocks.emplace_back(start + 4, start + 4 + size);
                    start += 4 + size;
                }
            }

            ahead += 12 + length;
        }

        while (at < bytes.size()) {
            if (bytes.size() - at < 12) {
                error = "The file is cut short.";
                return false;
            }

            std::string tag = bytes.substr(at, 4);
            size_t length = get32(bytes, at + 4);
            if (length > bytes.size() - at - 12) {
                error = "The file is cut short inside chunk " + tag + ".";
                return false;
            }

            if (get32(bytes, at + 8 + length) != crc32(bytes.data() + at + 8, length)) {
                error = "Chunk " + tag + " is damaged (checksum mismatch).";
                return false;
            }

            std::string body = tag == "KEYS" ? std::string() : bytes.substr(at + 8, length);
            at += 12 + length;
            if (tag == "KEYS") {
                continue;
            }

            if (tag == "SNDF") {
                const size_t name = length >= 4 ? get32(body, 0) : length;
                if (length < 4 || name > length - 4) {
                    error = "Chunk SNDF is damaged.";
                    return false;
                }

                document.soundFiles[body.substr(
                    4,
                    name
                                    )].bytes = std::make_shared<const std::string>(body.substr(4 + name));

                continue;
            }

            if (tag != "ADDN" && tag != "SOND" && tag != "INFO" && tag != "SKEL" && tag != "ANIM" && tag != "SHAP"
                && tag != "TIME" && tag != "CAST") {
                document.unknownChunks.emplace_back(tag, body);
                continue;
            }

            Json json;
            if (!Json::parse(body, json, error)) {
                error = "Chunk " + tag + ": " + error;
                return false;
            }

            if (tag == "INFO") {
                document.name = json["name"].asText("Untitled");
                document.author = json["author"].asText();
                document.fps = std::clamp(json["fps"].asFloat(30), 1.f, 240.f);
                document.start = std::clamp(json["start"].asInteger(0), -1000000, 1000000);
                document.end = std::clamp(json["end"].asInteger(60), document.start, document.start + 1000000);
                document.loop = json["loop"].asBool(true);
            } else if (tag == "SKEL") {
                gotSkeleton = true;
                document.skeleton.name = json["name"].asText();
                document.skeleton.bones = bonesFrom(json["bones"]);
            } else if (tag == "CAST") {
                document.activeCast = json["active"].asInteger(-1);
                document.stageName = json["place"].asText();
                document.stagePlace = json["area"].asText();
                document.stageOrigin = vector(json["origin"]);

                document.stageHeading = json["heading"].asFloat();
                document.portable = json["portable"].asBool();

                for (auto& item : json["members"].items()) {
                    CastMember member;
                    member.name = item["name"].asText();
                    member.ref = item["ref"].asText();
                    member.person = item["person"].asText();

                    member.skeleton.name = item["skeleton"].asText();
                    member.skeleton.bones = bonesFrom(item["bones"]);

                    member.tracks = tracksFrom(item["tracks"], packed, blocks, damaged);
                    document.cast.push_back(std::move(member));
                }

                document.activeCast = std::clamp(document.activeCast, -1, int(document.cast.size()) - 1);
            } else if (tag == "ADDN") {
                for (auto& [id, data] : json.members()) {
                    for (auto& [k, v] : data.members()) {
                        document.addonData[id][k] = v.asText();
                    }
                }
            } else if (tag == "SOND") {
                for (auto& item : json["sounds"].items()) {
                    SoundCue cue;
                    cue.frame = item["frame"].asFloat();
                    cue.file = item["file"].asText();
                    cue.text = item["text"].asText();

                    cue.actor = item["actor"].asText();
                    cue.volume = std::clamp(item["volume"].asFloat(1), 0.f, 8.f);
                    cue.skip = std::max(0.f, item["skip"].asFloat());

                    cue.length = std::clamp(item["length"].asFloat(), 0.f, 86400.f);
                    cue.fadeIn = std::max(0.f, item["fadeIn"].asFloat());
                    cue.fadeOut = std::max(0.f, item["fadeOut"].asFloat());

                    cue.lips = item["lips"].asBool(true);
                    cue.muted = item["muted"].asBool();
                    document.sounds.push_back(std::move(cue));
                }
            } else if (tag == "ANIM") {
                document.tracks = tracksFrom(
                    json["tracks"],
                    packed,
                    blocks,
                    damaged
                );
            } else if (tag == "SHAP") {
                for (auto& item : json["shapes"].items()) {
                    Shape shape;
                    shape.name = item["name"].asText();
                    shape.kind = pick(kShape, item["kind"], ShapeKind::Box);

                    shape.base = transform(item["base"]);
                    shape.color = vector(item["color"], shape.color);
                    shape.attachBone = item["attach"].asText();

                    shape.visible = item["visible"].asBool(true);
                    shape.attachActor = item["actor"].asText();
                    shape.model = item["model"].asText();

                    shape.intensity = item["intensity"].asFloat(shape.intensity);
                    shape.low = vector(item["lo"], {});
                    shape.high = vector(item["hi"], {});
                    shape.ropeActor = item["ropeActor"].asText();
                    shape.ropeBone = item["ropeBone"].asText();

                    if (!item["positions"].isNull()) {
                        auto meshData = std::make_shared<MeshData>();
                        auto& v = item["positions"].items();
                        for (size_t i = 0; i + 2 < v.size(); i += 3) {
                            meshData->positions.push_back({v[i].asFloat(), v[i + 1].asFloat(), v[i + 2].asFloat()});
                        }

                        auto& ix = item["indices"].items();
                        for (size_t i = 0; i + 2 < ix.size(); i += 3) {
                            int a = ix[i].asInteger(-1), b = ix[i + 1].asInteger(-1), c = ix[i + 2].asInteger(-1),
                                high = int(meshData->positions.size());
                            if (std::min({a, b, c}) >= 0 && std::max({a, b, c}) < high) {
                                for (int x : {a, b, c}) {
                                    meshData->indices.push_back(uint32_t(x));
                                }
                            }
                        }

                        shape.mesh = meshData;
                    }

                    document.shapes.push_back(shape);
                }
            } else {
                for (auto& item : json["markers"].items()) {
                    document.markers.push_back(
                        {item["frame"].asFloat(), item["text"].asText(), pick(kMarker, item["kind"], MarkerKind::Note),
                         false,
                         item["source"].asText()}
                    );
                }

                for (auto& item : json["vfx"].items()) {
                    document.vfx.push_back(
                        {item["frame"].asFloat(), item["duration"].asFloat(20), pick(kVfx, item["kind"], VfxKind::Fire),
                         item["bone"].asText(), item["source"].asText(), item["actor"].asText(),
                         item["scale"].asFloat(1), false,
                         item["name"].asText(), item["muted"].asBool()}
                    );
                }

                for (auto& item : json["camera"].items()) {
                    Camera camera;
                    camera.target = vector(item["target"]);
                    camera.yaw = item["yaw"].asFloat();
                    camera.pitch = item["pitch"].asFloat();

                    camera.distance = item["distance"].asFloat(260);
                    camera.fov = item["fov"].asFloat(40);
                    camera.shake = item["shake"].asFloat();

                    camera.roll = item["roll"].asFloat();
                    document.camera.push_back(
                        {item["frame"].asFloat(), camera, item["cut"].asBool(), false,
                         item["straight"].asBool()}
                    );
                }

                document.sortMarkers();
            }
        }

        if (damaged) {
            error = "Chunk KEYS is damaged.";
            return false;
        }

        if (!gotSkeleton || document.skeleton.bones.empty()) {
            document.skeleton = makeHumanoid();
        }

        out = std::move(document);
        return true;
    }

    bool readFile(const std::string& path, std::string& out, std::string& error) {
        std::ifstream file(toPath(path), std::ios::binary);
        if (!file) {
            error = "Could not open " + path;
            return false;
        }

        std::ostringstream content;
        content << file.rdbuf();
        out = content.str();

        return true;
    }

    bool writeFile(const std::string& path, const std::string& bytes, std::string& error) {
        namespace fs = std::filesystem;
        std::error_code problem;

        const fs::path target = toPath(path), unfinished = toPath(path + ".tmp");
        if (target.has_parent_path()) {
            fs::create_directories(target.parent_path(), problem);
        }

        {
            std::ofstream file(unfinished, std::ios::binary | std::ios::trunc);
            file.write(bytes.data(), std::streamsize(bytes.size()));
            file.flush();

            if (!file) {
                error = "Could not write " + path;
                return false;
            }
        }

        fs::rename(unfinished, target, problem);
        if (problem) {
            error = "Could not replace " + path + ": " + problem.message();
            return false;
        }

        return true;
    }
}   // namespace bb
