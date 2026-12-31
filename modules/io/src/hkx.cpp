#include "blenderborn/io/hkx.h"

#include <cstring>
#include <map>
#include <set>

namespace bb {
    namespace {
        constexpr size_t kMaxBlock = 256;   // frames per spline block, neighbours share one frame

        // Field offsets that differ between 32-bit (LE) and 64-bit (SE) files.
        struct Layout {
            int pointerSize;
            size_t arrayHeader() const {
                return pointerSize == 8 ? 16 : 12;
            }

            size_t pick(size_t le, size_t se) const {
                return pointerSize == 8 ? se : le;
            }
        };

        // ---------------------------------------------------------------- reading
        class Packfile {
        public:
            bool open(const std::string& source, std::string& error) {
                source_ = &source;
                static const uint8_t magic[8] = {0x57, 0xE0, 0xE0, 0x57, 0x10, 0xC0, 0xC0, 0x10};
                if (source.size() < 0xD0 || std::memcmp(source.data(), magic, 8)) {
                    error = "This is not a Havok packfile.";
                    return false;
                }

                uint32_t version = u32(12);
                layout.pointerSize = uint8_t(source[16]);
                if (version != 8 || (layout.pointerSize != 4 && layout.pointerSize != 8) || source[17] != 1) {
                    error = "Unsupported Havok file (version " + std::to_string(version)
                        + "). Skyrim uses version 8.";
                    return false;
                }

                uint32_t sections = u32(20);
                havokVersion = std::string(source.data() + 40, strnlen(source.data() + 40, 16));
                if (sections < 1 || sections > 8 || 0x40 + sections * 48 > source.size()) {
                    error = "Damaged Havok header.";
                    return false;
                }

                for (uint32_t i = 0; i < sections; ++i) {
                    size_t header = 0x40 + i * 48;
                    Section section{};
                    for (int k = 0; k < 7; ++k) {
                        section.words[k] = u32(header + 20 + size_t(k) * 4);
                    }

                    if (uint64_t(section.words[0]) + section.words[6] > source.size()) {
                        error = "The Havok file is cut short.";
                        return false;
                    }

                    sec_.push_back(section);
                    if (!std::strncmp(source.data() + header, "__data__", 9)) {
                        data_ = int(i);
                    }
                }

                if (data_ < 0) {
                    error = "The Havok file has no data section.";
                    return false;
                }

                const Section& section = sec_[size_t(data_)];
                for (uint32_t o = section.words[1]; o + 8 <= section.words[2]; o += 8) {
                    if (uint32_t a = u32(section.words[0] + o); a != ~0u) {
                        pointers_[a] = u32(section.words[0] + o + 4);
                    }
                }

                for (uint32_t o = section.words[2]; o + 12 <= section.words[3]; o += 12) {
                    if (uint32_t a =
                            u32(section.words[0] + o); a != ~0u && u32(section.words[0] + o + 4) == uint32_t(data_)) {
                        pointers_[a] = u32(section.words[0] + o + 8);
                    }
                }

                for (uint32_t o = section.words[3]; o + 12 <= section.words[4]; o += 12) {
                    uint32_t a = u32(section.words[0] + o), sc = u32(section.words[0] + o + 4),
                             n = u32(section.words[0] + o + 8);
                    if (a != ~0u && sc < sec_.size()) {
                        objects.emplace_back(a, text(uint64_t(sec_[sc].words[0]) + n));
                    }
                }

                return true;
            }

            uint32_t u32(uint64_t o) const {
                uint32_t v = 0;
                if (o + 4 <= source_->size()) {
                    std::memcpy(&v, source_->data() + o, 4);
                }
                return v;
            }

            uint64_t base() const {
                return sec_[size_t(data_)].words[0];
            }

            uint32_t i32(uint64_t o) const {
                return u32(base() + o);
            }

            float f32(uint64_t o) const {
                uint32_t v = i32(o);
                float f;
                std::memcpy(&f, &v, 4);
                return std::isfinite(f) ? f : 0;
            }

            int16_t i16(uint64_t o) const {
                return int16_t(i32(o) & 0xFFFF);
            }

            std::string text(uint64_t abs) const {
                if (abs >= source_->size()) {
                    return {};
                }
                return {source_->data() + abs, strnlen(source_->data() + abs, source_->size() - abs)};
            }

            int64_t pointer(uint64_t o) const {
                auto it = pointers_.find(uint32_t(o));
                return it == pointers_.end() ? -1 : int64_t(it->second);
            }

            std::string string(uint64_t o) const {
                auto p = pointer(o);
                return p < 0 ? "" : text(base() + uint64_t(p));
            }

            struct Array {
                uint64_t at = 0;
                size_t count = 0;
            };
            Array array(uint64_t offset, size_t stride) const {   // count is clamped to what the file can hold
                auto p = pointer(offset);
                if (p < 0) {
                    return {};
                }

                uint64_t room = source_->size() > base() + uint64_t(p) ? source_->size() - base() - uint64_t(p) : 0;
                return {uint64_t(p),
                        size_t(std::min<uint64_t>(i32(offset + uint64_t(layout.pointerSize)), room / stride))};
            }

            const uint8_t* raw(uint64_t o) const {
                return reinterpret_cast<const uint8_t*>(source_->data()) + base() + o;
            }

            int64_t object(const char* className) const {
                for (auto& o : objects) {
                    if (o.second == className) {
                        return o.first;
                    }
                }

                return -1;
            }

            Transform transformAt(uint64_t o) const {
                return {{f32(o), f32(o + 4), f32(o + 8)},
                    normalize(Quat{f32(o + 28), f32(o + 16), f32(o + 20), f32(o + 24)}),
                    {f32(o + 32), f32(o + 36), f32(o + 40)}};
            }

            Layout layout{8};
            std::string havokVersion;
            std::vector<std::pair<uint32_t, std::string>> objects;

        private:
            struct Section {
                uint32_t words[7];
            };
            const std::string* source_ = nullptr;
            std::vector<Section> sec_;
            int data_ = -1;
            std::map<uint32_t, uint32_t> pointers_;
        };

        // ---------------------------------------------------------------- quaternion packing
        // "Smallest three": drop the largest component, store the others, plus its index and sign.
        constexpr float kStep40 = 0.000345436f, kStep48 = 0.000043161f;
        Quat rebuild(const float v[3], int missing, bool neg) {
            float w = std::sqrt(std::max(0.f, 1 - v[0] * v[0] - v[1] * v[1] - v[2] * v[2])), c[4];
            for (int i = 0, k = 0; i < 4; ++i) {
                c[i] = i == missing ? (neg ? -w : w) : v[k++];
            }
            return {c[3], c[0], c[1], c[2]};   // file order is x y z w
        }

        struct Cursor {
            const uint8_t* begin, * at, * end;
            bool ok = true;
            template <class T>
            T get() {
                T value{};
                if (size_t(end - at) < sizeof(T)) {
                    ok = false;
                    return value;
                }

                std::memcpy(&value, at, sizeof(T));
                at += sizeof(T);
                return value;
            }

            void align(size_t a) {
                size_t o = (size_t(at - begin) + a - 1) / a * a;
                if (o > size_t(end - begin)) {
                    ok = false;
                } else {
                    at = begin + o;
                }
            }
        };
        enum RotationKind { Polar32,
                            Three40,
                            Three48,
                            Three24,
                            Straight16,
                            Raw };
        Quat readQuat(Cursor& cursor, int kind) {
            float parts[3];
            if (kind == Three40) {
                uint64_t bits = 0;
                for (int i = 0; i < 5; ++i) {
                    bits |= uint64_t(cursor.get<uint8_t>()) << (8 * i);
                }
                for (int i = 0; i < 3; ++i) {
                    parts[i] = (int((bits >> (12 * i)) & 0xFFF) - 0x7FF) * kStep40;
                }

                return rebuild(parts, int(bits >> 36) & 3, (bits >> 38) & 1);
            }

            if (kind == Three48) {
                uint16_t words[3];
                for (auto& x : words) {
                    x = cursor.get<uint16_t>();
                }
                for (int i = 0; i < 3; ++i) {
                    parts[i] = (int(words[i] & 0x7FFF) - 0x3FFF) * kStep48;
                }

                return rebuild(parts, ((words[1] >> 14) & 2) | (words[0] >> 15), words[2] >> 15);
            }

            if (kind == Raw) {
                float f[4];
                for (auto& x : f) {
                    x = cursor.get<float>();
                }
                return normalize(Quat{f[3], f[0], f[1], f[2]});
            }

            cursor.ok = false;   // the remaining three kinds do not occur in the game's files as far as we know
            return {};
        }

        void writeQuat48(std::string& out, Quat q) {
            float parts[4] = {q.x, q.y, q.z, q.w};
            int largest = 0;
            for (int i = 1; i < 4; ++i) {
                if (std::fabs(parts[i]) > std::fabs(parts[largest])) {
                    largest = i;
                }
            }

            uint16_t words[3];
            for (int i = 0, k = 0; i < 4; ++i) {
                if (i != largest) {
                    words[k++] = uint16_t(std::clamp(int(std::lround(parts[i] / kStep48)) + 0x3FFF, 0, 0x7FFF));
                }
            }

            words[0] |= uint16_t((largest & 1) << 15);
            words[1] |= uint16_t((largest >> 1) << 15);
            words[2] |= uint16_t((parts[largest] < 0) << 15);
            out.append(reinterpret_cast<char*>(words), 6);
        }

        // ---------------------------------------------------------------- B-spline evaluation
        struct Spline {
            int count = 0, degree = 0;   // n = last control point index
            std::vector<uint8_t> knots;
            bool read(Cursor& cursor) {
                count = cursor.get<uint16_t>();
                degree = cursor.get<uint8_t>();
                if (!cursor.ok || degree < 0 || degree > 3
                    || size_t(cursor.end - cursor.at) < size_t(count + degree + 2)) {
                    return cursor.ok = false;
                }

                knots.assign(cursor.at, cursor.at + count + degree + 2);
                cursor.at += count + degree + 2;
                return true;
            }

            // Fills degree+1 weights and returns the index of the first control point they apply to.
            int basis(float time, float w[4]) const {
                int slot = degree;
                while (slot < count && time >= knots[size_t(slot + 1)]) {
                    ++slot;
                }

                w[0] = 1;
                for (int k = 1; k <= degree; ++k) {
                    float saved = 0;
                    for (int r = 0; r < k; ++r) {
                        float right = knots[size_t(slot + r + 1)] - time, left = time - knots[size_t(slot + 1 - k + r)],
                              den = right + left;
                        float x = den > 0 ? w[r] / den : 0;
                        w[r] = saved + right * x;
                        saved = left * x;
                    }

                    w[k] = saved;
                }

                return slot - degree;
            }
        };

        // Decodes a location or scale channel for every frame of one block.
        void decodeVectors(Cursor& cursor, int mask, int bits16, float identity, int frames, std::vector<Vec3>& out) {
            out.assign(size_t(frames), {identity, identity, identity});
            if (!mask) {
                return;
            }

            int dynamicMask = mask >> 4, stat = mask & 7;
            Spline spline;
            if (dynamicMask && !spline.read(cursor)) {
                return;
            }

            cursor.align(4);
            float low[3], high[3];

            for (int i = 0; i < 3; ++i) {
                if (dynamicMask >> i & 1) {
                    low[i] = cursor.get<float>();
                    high[i] = cursor.get<float>();
                } else if (stat >> i & 1) {
                    float v = cursor.get<float>();
                    for (auto& o : out) {
                        o[i] = v;
                    }
                }
            }

            if (dynamicMask) {
                std::vector<Vec3> points(size_t(spline.count) + 1);
                for (auto& p : points) {
                    for (int i = 0; i < 3; ++i) {
                        if (dynamicMask >> i & 1) {
                            p[i] = lerp(
                                low[i],
                                high[i],
                                bits16 ? cursor.get<uint16_t>() / 65535.f : cursor.get<uint8_t>() / 255.f
                            );
                        }
                    }
                }

                for (int frame = 0; frame < frames && cursor.ok && spline.count >= spline.degree; ++frame) {
                    float w[4];
                    int at = spline.basis(float(frame), w);

                    Vec3 value;
                    for (int k = 0; k <= spline.degree; ++k) {
                        value += points[size_t(at + k)] * w[k];
                    }

                    for (int i = 0; i < 3; ++i) {
                        if (dynamicMask >> i & 1) {
                            out[size_t(frame)][i] = value[i];
                        }
                    }
                }
            }

            cursor.align(4);
        }

        void decodeRotations(Cursor& cursor, int mask, int kind, int frames, std::vector<Quat>& out) {
            out.assign(size_t(frames), {});
            if (mask >> 4) {
                Spline spline;
                if (!spline.read(cursor)) {
                    return;
                }

                cursor.align(
                    kind == Three48 ? 2 : kind == Raw || kind == Polar32 ? 4
                    : 1
                );

                std::vector<Quat> points(size_t(spline.count) + 1);
                for (auto& p : points) {
                    p = readQuat(cursor, kind);
                }

                for (int frame = 0; frame < frames && cursor.ok && spline.count >= spline.degree; ++frame) {
                    float w[4];
                    int at = spline.basis(float(frame), w);

                    Quat r{0, 0, 0, 0};
                    for (int k = 0; k <= spline.degree; ++k) {
                        Quat p = points[size_t(at + k)];
                        r = {r.w + p.w * w[k], r.x + p.x * w[k], r.y + p.y * w[k], r.z + p.z * w[k]};
                    }

                    out[size_t(frame)] = normalize(r);
                }
            } else if (mask & 15) {
                out.assign(size_t(frames), readQuat(cursor, kind));
            }

            cursor.align(4);
        }

        // ---------------------------------------------------------------- writing
        class Builder {
        public:
            explicit Builder(HkxTarget hkxTarget)
                : layout{hkxTarget == HkxTarget::SE ? 8 : 4} {}

            Layout layout;
            std::string data;
            size_t allocate(size_t n, size_t a = 16) {
                data.resize((data.size() + a - 1) / a * a, 0);
                size_t at = data.size();
                data.resize(at + n, 0);
                return at;
            }

            template <class T>
            void put(size_t at, T v) {
                std::memcpy(data.data() + at, &v, sizeof v);
            }

            void string(size_t field, const std::string& s) {
                size_t at = allocate(s.size() + 1, 2);
                std::memcpy(data.data() + at, s.data(), s.size());
                local.emplace_back(field, at);
            }

            size_t array(size_t field, size_t count, size_t stride, size_t align = 16) {
                put<uint32_t>(field + size_t(layout.pointerSize), uint32_t(count));
                put<uint32_t>(field + size_t(layout.pointerSize) + 4, uint32_t(count) | 0x80000000u);   // "memory not owned"
                if (!count) {
                    return 0;
                }

                size_t at = allocate(count * stride, align);
                local.emplace_back(field, at);
                return at;
            }

            size_t object(const char* className, size_t size) {
                size_t at = allocate(size);
                instances.emplace_back(at, className);
                return at;
            }

            std::string finish() {
                static const std::pair<const char*, uint32_t> classes[] = {
                    {"hkClass", 0x75585EF6}, {"hkClassMember", 0x5C7EA4C2}, {"hkClassEnum", 0x8A3609CF},
                    {"hkClassEnumItem", 0xCE6F8A6C}, {"hkRootLevelContainer", 0x2772C11E},
                    {"hkaAnimationContainer", 0x8DC20333}, {"hkaSplineCompressedAnimation", 0x792EE0BB},
                    {"hkaAnimationBinding", 0x66EAC971}};

                std::string names;
                std::map<std::string, uint32_t> at;

                auto u32 = [](std::string& s, uint32_t v) { s.append(reinterpret_cast<char*>(&v), 4); };
                for (auto& c : classes) {
                    u32(names, c.second);
                    names += '\t';
                    at[c.first] = uint32_t(names.size());
                    names += c.first;
                    names += '\0';
                }

                auto pad = [](std::string& s, char c) {
                    while (s.size() % 16) {
                        s += c;
                    }
                };

                pad(names, char(0xFF));
                pad(data, 0);
                uint32_t off[4] = {uint32_t(data.size())};

                for (auto& l : local) {
                    u32(data, uint32_t(l.first));
                    u32(data, uint32_t(l.second));
                }

                pad(data, char(0xFF));
                off[1] = uint32_t(data.size());
                for (auto& g : global) {
                    u32(data, uint32_t(g.first));
                    u32(data, 2);
                    u32(data, uint32_t(g.second));
                }

                pad(data, char(0xFF));
                off[2] = uint32_t(data.size());
                for (auto& v : instances) {
                    u32(data, uint32_t(v.first));
                    u32(data, 0);
                    u32(data, at[v.second]);
                }

                pad(data, char(0xFF));
                off[3] = uint32_t(data.size());

                std::string out("\x57\xE0\xE0\x57\x10\xC0\xC0\x10\0\0\0\0", 12);
                u32(out, 8);
                out += char(layout.pointerSize);
                out += '\1';
                out += '\0';
                out += '\1';   // pointer size, little endian, no padding reuse, empty bases

                for (uint32_t v : {3u, 2u, 0u, 0u, at["hkRootLevelContainer"]}) {
                    u32(out, v);
                }

                out += "hk_2010.2.0-r1";
                out += '\0';
                out += char(0xFF);
                u32(out, 0);
                u32(out, ~0u);

                auto section = [&](const char* n, uint32_t start, const uint32_t (& offsets)[6]) {
                    std::string t(n);
                    t.resize(19, 0);
                    out += t;
                    out += char(0xFF);
                    u32(out, start);

                    for (uint32_t x : offsets) {
                        u32(out, x);
                    }
                };

                uint32_t n = uint32_t(names.size()), start = 0xD0;
                section("__classnames__", start, {n, n, n, n, n, n});
                section("__types__", start + n, {0, 0, 0, 0, 0, 0});
                section("__data__", start + n, {off[0], off[1], off[2], off[3], off[3], off[3]});

                return out + names + data;
            }

            std::vector<std::pair<size_t, size_t>> local, global;
            std::vector<std::pair<size_t, std::string>> instances;
        };

        void putU16(std::string& o, unsigned v) {
            o += char(v);
            o += char(v >> 8);
        }

        void appendFloat(std::string& o, float v) {
            o.append(reinterpret_cast<char*>(&v), 4);
        }

        void align4(std::string& o) {
            while (o.size() % 4) {
                o += '\0';
            }
        }

        // A degree-1 spline with one control point per frame: exact at every frame, linear between, as the
        // editor's own frame-baked preview is.
        void putKnots(std::string& out, size_t frames) {
            putU16(out, unsigned(frames - 1));
            out += '\1';
            out += '\0';

            for (size_t i = 0; i < frames; ++i) {
                out += char(i);
            }

            out += char(frames - 1);
        }

        int encodeVectors(std::string& out, const std::vector<Vec3>& values, float identity, float tolerance) {
            int mask = 0;
            Vec3 low = values[0], high = values[0];
            for (auto& x : values) {
                for (int i = 0; i < 3; ++i) {
                    low[i] = std::min(low[i], x[i]);
                    high[i] = std::max(high[i], x[i]);
                }
            }

            for (int i = 0; i < 3; ++i) {
                if (high[i] - low[i] > tolerance) {
                    mask |= 16 << i;
                } else if (std::fabs(values[0][i] - identity) > tolerance * .1f) {
                    mask |= 1 << i;
                }
            }

            if (!mask) {
                return 0;
            }
            if (mask >> 4) {
                putKnots(out, values.size());
            }

            align4(out);
            for (int i = 0; i < 3; ++i) {
                if (mask >> (4 + i) & 1) {
                    appendFloat(out, low[i]);
                    appendFloat(out, high[i]);
                } else if (mask >> i & 1) {
                    appendFloat(out, values[0][i]);
                }
            }

            if (mask >> 4) {
                for (auto& x : values) {
                    for (int i = 0; i < 3; ++i) {
                        if (mask >> (4 + i) & 1) {
                            putU16(out, unsigned(std::lround(clamp01((x[i] - low[i]) / (high[i] - low[i])) * 65535)));
                        }
                    }
                }
            }

            align4(out);
            return mask;
        }

        int encodeRotations(std::string& out, const std::vector<Quat>& values) {
            bool moves = false;
            for (auto& q : values) {
                moves |= angleBetween(q, values[0]) > 1e-4f;
            }
            if (!moves && angleBetween(values[0], {}) < 1e-5f) {
                return 0;
            }

            if (moves) {
                putKnots(out, values.size());
                if (out.size() % 2) {
                    out += '\0';
                }
                for (auto& q : values) {
                    writeQuat48(out, q);
                }
            } else {
                writeQuat48(out, values[0]);
            }

            align4(out);
            return moves ? 0xF0 : 0x0F;
        }
    }   // namespace

    std::string HkxInfo::summary() const {
        std::string s = is64 ? "Skyrim SE/AE (64-bit)" : "Skyrim LE (32-bit)";
        s += hasAnimation ? ", animation" : hasSkeleton ? ", skeleton"
            : isBehavior    ? ", behavior graph"
            : ", other data";
        return s + ", " + std::to_string(classes.size()) + " objects, " + havokVersion;
    }

    bool inspectHkx(const std::string& bytes, HkxInfo& out, std::string& error) {
        Packfile file;
        if (!file.open(bytes, error)) {
            return false;
        }

        out = {};
        out.is64 = file.layout.pointerSize == 8;
        out.havokVersion = file.havokVersion;

        for (auto& x : file.objects) {
            out.classes.push_back(x.second);
            out.hasSkeleton |= x.second == "hkaSkeleton";
            out.hasAnimation |= x.second == "hkaAnimationBinding";
            out.isBehavior |= x.second.starts_with("hkb");
        }

        return true;
    }

    bool readHkxSkeleton(const std::string& bytes, Skeleton& out, std::string& error) {
        Packfile file;
        if (!file.open(bytes, error)) {
            return false;
        }

        int64_t at = file.object("hkaSkeleton");   // the first is the animation rig, a second one is the ragdoll
        if (at < 0) {
            error = "This HKX file has no skeleton in it.";
            return false;
        }

        uint64_t object = uint64_t(at);
        auto parent = file.array(object + file.layout.pick(12, 24), 2), bones = file.array(
            object + file.layout.pick(
                24,
                40
            ),
            file.layout.pick(8, 16)
            ),
             pose = file.array(object + file.layout.pick(36, 56), 48);

        if (!bones.count || parent.count != bones.count || pose.count != bones.count) {
            error = "The skeleton in this file is incomplete.";
            return false;
        }

        Skeleton skeleton;
        skeleton.name = file.string(object + file.layout.pick(8, 16));

        for (size_t i = 0; i < bones.count; ++i) {
            Bone bone;
            bone.name = file.string(bones.at + i * file.layout.pick(8, 16));
            bone.parent = file.i16(parent.at + i * 2);

            bone.rest = file.transformAt(pose.at + i * 48);
            if (bone.parent >= int(i) || bone.parent < -1) {
                error = "The skeleton's bone order is damaged.";
                return false;
            }

            skeleton.bones.push_back(bone);
        }

        out = std::move(skeleton);
        return true;
    }

    bool readHkxAnimation(const std::string& bytes, const Skeleton& skeleton, SampledClip& out, std::string& error) {
        Skeleton body = skeleton;
        if (!body.bones.empty() && body.bones[0].name == kPlaceBone) {
            body.bones.erase(body.bones.begin());
            for (auto& bone : body.bones) {
                --bone.parent;
            }
        }

        Packfile file;
        if (!file.open(bytes, error)) {
            return false;
        }

        int64_t bind = file.object("hkaAnimationBinding"), spline = file.object("hkaSplineCompressedAnimation"),
                interleaved = file.object("hkaInterleavedUncompressedAnimation");
        if (spline < 0 && interleaved < 0) {
            const bool isSkeleton = file.object("hkaSkeleton") >= 0;
            error = isSkeleton ? "This file is a skeleton, not an animation."
                : "No supported animation found in this file.";
            return false;
        }

        uint64_t animation = uint64_t(spline >= 0 ? spline : interleaved);
        float duration = file.f32(animation + file.layout.pick(12, 20));

        uint32_t tracks = file.i32(animation + file.layout.pick(16, 24));
        if (!tracks || tracks > 4096) {
            error = "The animation has an unreasonable number of tracks.";
            return false;
        }

        std::vector<int> bone(tracks);
        for (uint32_t i = 0; i < tracks; ++i) {
            bone[i] = int(i);   // an empty list means track i drives bone i
        }

        if (bind >= 0) {
            auto map = file.array(uint64_t(bind) + file.layout.pick(16, 32), 2);
            for (size_t i = 0; i < map.count && i < tracks; ++i) {
                bone[i] = file.i16(map.at + i * 2);
            }
        }

        for (int x : bone) {
            if (x < 0 || x >= int(body.bones.size())) {
                error = "This animation drives bone #" + std::to_string(x)
                    + ", but the loaded skeleton has only " + std::to_string(body.bones.size())
                    + " bones. Load the skeleton.hkx it was made for.";
                return false;
            }
        }

        SampledClip clip;
        clip.skeleton = body;

        if (spline >= 0) {
            uint32_t frames = file.i32(animation + file.layout.pick(40, 56)),
                     blocks = file.i32(animation + file.layout.pick(44, 60)),
                     per = file.i32(
                animation + file.layout.pick(
                    48,
                    64
                )
                     );

            uint32_t maskSize = file.i32(animation + file.layout.pick(52, 68));
            auto offs = file.array(animation + file.layout.pick(68, 88), 4),
                 data = file.array(
                animation + file.layout.pick(116, 152),
                1
                 );

            if (!frames || frames > 1000000 || per < 2 || per > 256 || offs.count < blocks
                || uint64_t(frames) > uint64_t(blocks) * (per - 1) + 1 || maskSize < tracks * 4) {
                error = "The animation's block table is damaged.";
                return false;
            }

            clip.frames.assign(frames, body.restPose());
            std::vector<Vec3> position, scales;

            std::vector<Quat> rotation;
            for (uint32_t k = 0; k < blocks; ++k) {
                uint32_t at = file.i32(offs.at + k * 4), first = k * (per - 1);
                if (first >= frames) {
                    break;
                }

                int count = int(std::min(per, frames - first));
                if (uint64_t(at) + maskSize > data.count) {
                    error = "The animation data is cut short.";
                    return false;
                }

                const uint8_t* p = file.raw(data.at + at);
                Cursor current{p, p + maskSize, p + (data.count - at)};

                for (uint32_t track = 0; track < tracks; ++track) {
                    const uint8_t* mask = p + track * 4;
                    decodeVectors(current, mask[1], mask[0] & 3, 0, count, position);
                    decodeRotations(current, mask[2], mask[0] >> 2 & 15, count, rotation);

                    decodeVectors(
                        current,
                        mask[3],
                        mask[0] >> 6,
                        1,
                        count,
                        scales
                    );

                    if (!current.ok) {
                        error = "Track " + std::to_string(track) + " uses an unsupported or damaged encoding.";
                        return false;
                    }

                    for (int i = 0; i < count; ++i) {
                        clip.frames[first + uint32_t(i)][size_t(bone[track])] = {position[size_t(i)],
                                                                                 rotation[size_t(i)],
                                                                                 scales[size_t(i)]};
                    }
                }
            }
        } else {
            auto trackNames = file.array(animation + file.layout.pick(40, 56), 48);
            size_t frames = trackNames.count / tracks;
            if (!frames) {
                error = "The animation has no frames.";
                return false;
            }

            clip.frames.assign(frames, body.restPose());
            for (size_t i = 0; i < frames * tracks; ++i) {
                clip.frames[i / tracks][size_t(bone[i % tracks])] = file.transformAt(trackNames.at + i * 48);
            }
        }

        clip.fps = duration > 0 && clip.frames.size() > 1 ? float(clip.frames.size() - 1) / duration : 30;
        if (std::fabs(clip.fps - std::round(clip.fps)) < .05f) {
            clip.fps = std::round(clip.fps);
        }

        auto ann = file.array(animation + file.layout.pick(28, 40), file.layout.pick(16, 24));
        for (size_t i = 0; i < ann.count; ++i) {
            size_t state = file.layout.pick(8, 16);
            auto event = file.array(ann.at + i * file.layout.pick(16, 24) + size_t(file.layout.pointerSize), state);
            for (size_t k = 0; k < event.count; ++k) {
                clip.events.push_back(
                    {file.f32(event.at + k * state) * clip.fps,
                     file.string(event.at + k * state + size_t(file.layout.pointerSize)),
                     MarkerKind::Event}
                );
            }
        }

        out = std::move(clip);
        return true;
    }

    bool writeHkxAnimation(const SampledClip& clip, HkxTarget target, std::string& out, std::string& error) {
        SampledClip prepared = clip;
        if (!prepared.skeleton.bones.empty() && prepared.skeleton.bones[0].name == kPlaceBone) {   // the game's rig has no such bone
            prepared.skeleton.bones.erase(prepared.skeleton.bones.begin());
            for (auto& bone : prepared.skeleton.bones) {
                --bone.parent;
            }
            for (auto& f : prepared.frames) {
                f.erase(f.begin());
            }
        }

        size_t tracks = prepared.skeleton.bones.size(), frames = prepared.frames.size();
        if (!tracks || !frames) {
            error = "There is nothing to export.";
            return false;
        }

        std::vector<Pose> poses = prepared.frames;
        if (frames == 1) {
            poses.push_back(poses[0]);
            frames = 2;   // a still pose becomes a two-frame clip
        }

        for (size_t t = 0; t < tracks; ++t) {
            for (size_t f = 1; f < frames; ++f) {
                if (dot(poses[f - 1][t].rotation, poses[f][t].rotation) < 0) {
                    poses[f][t].rotation = -poses[f][t].rotation;
                }
            }
        }

        size_t blocks = (frames - 2) / (kMaxBlock - 1) + 1;
        float secondsPerFrame = 1 / prepared.fps;

        std::string data;
        std::vector<uint32_t> offs, floatOffs;

        for (size_t b = 0; b < blocks; ++b) {
            size_t first = b * (kMaxBlock - 1), n = std::min(kMaxBlock, frames - first);
            std::string masks(tracks * 4, 0);

            for (size_t track = 0; track < tracks; ++track) {
                std::vector<Vec3> position, scales;
                std::vector<Quat> rotation;
                for (size_t f = 0; f < n; ++f) {
                    const Transform& transform = poses[first + f][track];
                    position.push_back(transform.translation);
                    rotation.push_back(transform.rotation);
                    scales.push_back(transform.scale);
                }

                masks[track * 4] = char(1 | Three48 << 2 | 1 << 6);
                int m1 = encodeVectors(masks, position, 0, 1e-3f), m2 = encodeRotations(masks, rotation),
                    m3 = encodeVectors(masks, scales, 1, 1e-4f);
                masks[track * 4 + 1] = char(m1);
                masks[track * 4 + 2] = char(m2);
                masks[track * 4 + 3] = char(m3);
            }

            floatOffs.push_back(uint32_t(masks.size()));
            while (masks.size() % 16) {
                masks += '\0';
            }

            offs.push_back(uint32_t(data.size()));
            data += masks;
        }

        Builder builder(target);
        const Layout sizes = builder.layout;
        size_t root = builder.object("hkRootLevelContainer", sizes.arrayHeader());
        size_t nv = builder.array(root, 1, sizes.pick(12, 24));
        builder.string(nv, "Merged Animation Container");
        builder.string(nv + size_t(sizes.pointerSize), "hkaAnimationContainer");
        size_t container = builder.object("hkaAnimationContainer", sizes.pick(68, 96));
        builder.global.emplace_back(nv + size_t(sizes.pointerSize) * 2, container);
        builder.array(container + sizes.pick(8, 16), 0, 1);

        size_t animations = builder.array(container + sizes.pick(20, 32), 1, size_t(sizes.pointerSize)),
               binds = builder.array(
            container + sizes.pick(
                32,
                48
            ),
            1,
            size_t(sizes.pointerSize)
               );

        builder.array(container + sizes.pick(44, 64), 0, 1);
        builder.array(container + sizes.pick(56, 80), 0, 1);

        size_t bind = builder.object("hkaAnimationBinding", sizes.pick(44, 72));
        builder.global.emplace_back(binds, bind);
        builder.string(bind + sizes.pick(8, 16), prepared.skeleton.name);

        size_t map = builder.array(bind + sizes.pick(16, 32), tracks, 2);
        for (size_t i = 0; i < tracks; ++i) {
            builder.put<int16_t>(map + i * 2, int16_t(i));
        }

        builder.array(bind + sizes.pick(28, 48), 0, 1);

        size_t animation = builder.object("hkaSplineCompressedAnimation", sizes.pick(132, 176));
        builder.global.emplace_back(animations, animation);
        builder.global.emplace_back(bind + sizes.pick(12, 24), animation);
        builder.put<int32_t>(animation + sizes.pick(8, 16), 5);   // HK_SPLINE_COMPRESSED_ANIMATION
        builder.put<float>(animation + sizes.pick(12, 20), float(frames - 1) * secondsPerFrame);
        builder.put<int32_t>(animation + sizes.pick(16, 24), int32_t(tracks));
        builder.put<int32_t>(animation + sizes.pick(40, 56), int32_t(frames));
        builder.put<int32_t>(animation + sizes.pick(44, 60), int32_t(blocks));
        builder.put<int32_t>(animation + sizes.pick(48, 64), int32_t(kMaxBlock));
        builder.put<int32_t>(animation + sizes.pick(52, 68), int32_t(tracks * 4));
        float bd = float(kMaxBlock - 1) * secondsPerFrame;
        builder.put<float>(animation + sizes.pick(56, 72), bd);
        builder.put<float>(animation + sizes.pick(60, 76), 1 / bd);
        builder.put<float>(animation + sizes.pick(64, 80), secondsPerFrame);

        size_t at = builder.array(animation + sizes.pick(28, 40), tracks, sizes.pick(16, 24));
        for (size_t t = 0; t < tracks; ++t) {
            size_t row = at + t * sizes.pick(16, 24), state = sizes.pick(8, 16);
            builder.string(row, prepared.skeleton.bones[t].name);

            size_t event = builder.array(row + size_t(sizes.pointerSize), t ? 0 : prepared.events.size(), state);
            for (size_t e = 0; !t && e < prepared.events.size(); ++e) {
                builder.put<float>(event + e * state, prepared.events[e].frame * secondsPerFrame);
                builder.string(event + e * state + size_t(sizes.pointerSize), prepared.events[e].text);
            }
        }

        auto putIntegers = [&](size_t field, const std::vector<uint32_t>& v) {
            size_t p = builder.array(field, v.size(), 4);
            for (size_t i = 0; i < v.size(); ++i) {
                builder.put(p + i * 4, v[i]);
            }
        };

        putIntegers(animation + sizes.pick(68, 88), offs);
        putIntegers(animation + sizes.pick(80, 104), floatOffs);
        putIntegers(animation + sizes.pick(92, 120), {});

        putIntegers(
            animation + sizes.pick(
                104,
                136
            ),
            {}
        );

        size_t dp = builder.array(animation + sizes.pick(116, 152), data.size(), 1);
        std::memcpy(builder.data.data() + dp, data.data(), data.size());
        out = builder.finish();

        return true;
    }
}   // namespace bb
