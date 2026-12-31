#include "blenderborn/core/skeleton.h"

#include "blenderborn/core/text.h"

#include <cctype>
#include <map>

namespace bb {
    int Skeleton::find(std::string_view name, int near) const {
        const int count = int(bones.size());
        if (near < 0 || near >= count) {
            near = 0;
        }

        for (int k = 0; k < count; ++k) {
            if (int i = near + k < count ? near + k : near + k - count; bones[size_t(i)].name == name) {
                return i;
            }
        }

        return -1;
    }

    Pose Skeleton::restPose() const {
        Pose pose;
        for (auto& bone : bones) {
            pose.push_back(bone.rest);
        }
        return pose;
    }

    Pose Skeleton::toWorld(const Pose& local) const {
        Pose pose(bones.size());
        for (size_t i = 0; i < bones.size(); ++i) {
            pose[i] = bones[i].parent < 0 ? local[i] : pose[bones[i].parent] * local[i];
        }
        return pose;
    }

    float Skeleton::boneLength(int i) const {
        for (auto& bone : bones) {
            if (bone.parent == i && length(bone.rest.translation) > .01f) {
                return length(bone.rest.translation);
            }
        }

        return 4.f;
    }

    int Skeleton::mirrorOf(int i) const {
        std::string name = bones[i].name;
        bool changed = false;

        auto swap = [&](const std::string& leftWord, const std::string& rightWord) {
            auto p = name.find(leftWord);
            auto q = name.find(rightWord);
            if (p != name.npos) {
                name.replace(p, leftWord.size(), rightWord);
                changed = true;
            } else if (q != name.npos) {
                name.replace(q, rightWord.size(), leftWord);
                changed = true;
            }
        };

        swap(" L ", " R ");
        if (changed) {
            swap("[L", "[R");
        }

        int m = changed ? find(name) : -1;
        return m < 0 ? i : m;
    }

    Skeleton makeHumanoid() {
        Skeleton skeleton;
        skeleton.name = kMannequinName;

        std::vector<Vec3> world;
        auto add = [&](const char* n, int parent, Vec3 w) {
            Bone bone;
            bone.name = n;
            bone.parent = parent;
            bone.rest.translation = parent < 0 ? w : w - world[parent];
            world.push_back(w);
            skeleton.bones.push_back(bone);

            return int(skeleton.bones.size()) - 1;
        };

        int root = add("NPC Root [Root]", -1, {});
        int com = add("NPC COM [COM ]", root, {0, 0, 69});
        int pelvis = add("NPC Pelvis [Pelv]", com, {0, 0, 69});
        int sp0 = add("NPC Spine [Spn0]", com, {0, -.5f, 74});
        int sp1 = add("NPC Spine1 [Spn1]", sp0, {0, -1, 83});
        int upperSpine = add("NPC Spine2 [Spn2]", sp1, {0, -1.5f, 93});
        int neck = add("NPC Neck [Neck]", upperSpine, {0, -1.5f, 109});
        add("NPC Head [Head]", neck, {0, -.3f, 115});

        for (int side = 0; side < 2; ++side) {
            float mirror = side ? 1.f : -1.f;   // the character's right hand is +X
            auto sideName = [&](const char* middle, const char* tag) {
                static std::string text;
                text = std::string("NPC ") + (side ? "R " : "L ") + middle + " [" + (side ? "R" : "L")
                    + tag
                    + "]";
                return text.c_str();
            };

            int th = add(sideName("Thigh", "Thg"), pelvis, {mirror* 6.4f, 0, 67});
            int cf = add(sideName("Calf", "Clf"), th, {mirror* 7.2f, .9f, 37});
            int ft = add(sideName("Foot", "ft "), cf, {mirror* 7.6f, -1.4f, 6.5f});
            add(sideName("Toe0", "Toe"), ft, {mirror* 8.2f, 6.5f, 2});
            int cl = add(sideName("Clavicle", "Clv"), upperSpine, {mirror* 2.4f, -.5f, 106});
            int ua = add(sideName("UpperArm", "Uar"), cl, {mirror* 11.8f, -1.4f, 105});
            int fa = add(sideName("Forearm", "Lar"), ua, {mirror* 20, -2.6f, 86});
            int hand = add(sideName("Hand", "Hnd"), fa, {mirror* 26, 1.2f, 69});
            const float fx[5] = {-1.4f, .1f, .3f, .5f, .7f}, fy[5] = {2.6f, 2, .7f, -.6f, -1.8f};
            const float length[5] = {2, 2.6f, 2.8f, 2.6f, 2.1f};

            for (int finger = 0; finger < 5; ++finger) {
                int p = hand;
                Vec3 at{mirror* (27.6f + fx[finger]), 1.6f + fy[finger], finger ? 64.4f : 66.6f};
                for (int j = 0; j < 3; ++j) {
                    std::string middle = "Finger" + std::to_string(finger) + std::to_string(j);
                    std::string tag = "F" + std::to_string(finger) + std::to_string(j);
                    p = add(sideName(middle.c_str(), tag.c_str()), p, at);
                    at += Vec3{mirror* .35f, finger ? .15f : .7f, -length[finger] * (j ? .75f : 1.f)};
                }
            }

            add(side ? "WEAPON" : "SHIELD", hand, {mirror* 27.6f, 3.f, 64});
        }

        return skeleton;
    }

    Skeleton withPlacement(Skeleton skeleton, const Transform& at) {
        if (!skeleton.bones.empty() && skeleton.bones[0].name == kPlaceBone) {
            skeleton.bones[0].rest = at;
            return skeleton;
        }

        for (auto& bone : skeleton.bones) {
            ++bone.parent;
        }

        skeleton.bones.insert(skeleton.bones.begin(), Bone{kPlaceBone, -1, at});
        return skeleton;
    }

    // Mirroring and retargeting work in the actor's own space, wherever it stands.
    static bool placed(const Skeleton& skeleton) {
        return !skeleton.bones.empty() && skeleton.bones[0].name == kPlaceBone;
    }

    static Skeleton atOrigin(Skeleton skeleton) {
        if (placed(skeleton)) {
            skeleton.bones[0].rest = {};
        }
        return skeleton;
    }

    static Pose atOrigin(const Skeleton& skeleton, Pose pose) {
        if (placed(skeleton)) {
            pose[0] = {};
        }
        return pose;
    }

    bool solveTwoBoneIK(const Skeleton& skeleton, Pose& local, int end, Vec3 target) {
        int elbow = end < 0 ? -1 : skeleton.bones[end].parent;
        int up = elbow < 0 ? -1 : skeleton.bones[elbow].parent;
        if (up < 0) {
            return false;
        }

        Pose pose = skeleton.toWorld(local);
        Quat endRotation = pose[end].rotation;
        Vec3 upper = pose[up].translation, middle = pose[elbow].translation, lower = pose[end].translation;

        float upperLength = length(middle - upper), lowerLength = length(lower - middle);
        if (upperLength < 1e-4f || lowerLength < 1e-4f) {
            return false;
        }

        Vec3 to = target - upper;
        float reach = std::clamp(
            length(to),
            std::fabs(upperLength - lowerLength) + 1e-3f,
            upperLength + lowerLength - 1e-3f
        );

        // 1. Bend the middle joint in its current plane until the chain has length d.
        Vec3 middleToUpper = normalize(upper - middle), middleToLower = normalize(lower - middle);
        Vec3 axis = cross(middleToUpper, middleToLower);
        if (length(axis) < 1e-4f) {
            axis = rotate(pose[elbow].rotation, {1, 0, 0});   // straight limb: pick a hinge
        }

        axis = normalize(axis);
        float now = std::acos(
            std::clamp(
                dot(
                    middleToUpper,
                    middleToLower
                ),
                -1.f,
                1.f
            )
        );

        float want = std::acos(
            std::clamp(
                (upperLength * upperLength + lowerLength * lowerLength - reach * reach)
                / (2 * upperLength * lowerLength),
                -1.f,
                1.f
            )
        );

        Quat bend = axisAngle(axis, want - now);
        lower = middle + rotate(bend, lower - middle);

        // 2. Swing the whole limb so the end lands on the target direction.
        Quat swing = fromTo(lower - upper, to);
        Quat upW = normalize(swing * pose[up].rotation), middleW = normalize(swing * bend * pose[elbow].rotation);
        Quat upParent = skeleton.bones[up].parent < 0 ? Quat{} : pose[skeleton.bones[up].parent].rotation;
        local[up].rotation = normalize(upParent.conjugate() * upW);
        local[elbow].rotation = normalize(upW.conjugate() * middleW);
        local[end].rotation = normalize(middleW.conjugate() * endRotation);

        return true;
    }

    Pose mirrorPose(const Skeleton& skeleton, const Pose& local0) {
        const Skeleton body = atOrigin(skeleton);
        const Pose local = atOrigin(body, local0);
        Pose rest = body.toWorld(body.restPose()), current = body.toWorld(local), out = local;

        std::vector<Quat> rotations(body.bones.size());
        for (size_t i = 0; i < rotations.size(); ++i) {
            int twin = body.mirrorOf(int(i));
            Quat d = current[twin].rotation * rest[twin].rotation.conjugate();
            d = {d.w, d.x, -d.y, -d.z};   // reflect the change across X=0
            rotations[i] = normalize(d * rest[i].rotation);
            int parent = body.bones[i].parent;
            out[i].rotation = parent < 0 ? rotations[i] : normalize(rotations[parent].conjugate() * rotations[i]);

            // Reflect how far the opposite bone was moved off its rest position.
            int mp = body.bones[twin].parent;
            Vec3 off = local[twin].translation - body.bones[twin].rest.translation;
            if (mp >= 0) {
                off = rotate(rest[mp].rotation, off);
            }

            off.x = -off.x;
            if (parent >= 0) {
                off = rotate(rest[parent].rotation.conjugate(), off);
            }

            out[i].translation = body.bones[i].rest.translation + off;
            out[i].scale = local[twin].scale;
        }

        if (placed(skeleton)) {
            out[0] = local0[0];
        }

        return out;
    }

    std::string canonicalBoneName(std::string_view in) {
        std::string name(in);
        if (auto c = name.rfind(':'); c != name.npos) {
            name = name.substr(c + 1);
        }
        if (auto b = name.find('['); b != name.npos) {
            name = name.substr(0, b);
        }

        std::string low;
        for (char c : name) {
            low += lowered(c);
        }

        char side = 0;
        auto cut = [&](const char* token, char s) {
            std::string t = token;
            auto p = low.find(t);
            if (!side && p != low.npos) {
                low.erase(p, t.size());
                side = s;
            }
        };

        cut("left", 'l');
        cut("right", 'r');
        cut(" l ", 'l');
        cut(" r ", 'r');

        auto tail = [&](const char* token, char s) {
            std::string t = token;
            if (!side && low.ends_with(t)) {
                low.erase(low.size() - t.size());
                side = s;
            }
        };

        tail(".l", 'l');
        tail(".r", 'r');
        tail("_l", 'l');
        tail("_r", 'r');

        std::string out;
        for (char c : low) {
            if (std::isalnum((unsigned char)c)) {
                out += c;
            }
        }

        if (out.starts_with("npc")) {
            out.erase(0, 3);
        }

        static const std::map<std::string, std::string> alias = {
            {"hips", "pelvis"}, {"upleg", "thigh"}, {"upperleg", "thigh"}, {"leg", "calf"}, {"lowerleg", "calf"},
            {"shin", "calf"}, {"shoulder", "clavicle"}, {"arm", "upperarm"}, {"lowerarm", "forearm"},
            {"toebase", "toe0"}, {"toe", "toe0"}, {"chest", "spine1"}, {"upperchest", "spine2"}};

        if (auto it = alias.find(out); it != alias.end()) {
            out = it->second;
        }

        return side ? out + "." + side : out;
    }

    Pose retarget(const Skeleton& skeleton, const Pose& pose, const Skeleton& body) {
        const Skeleton from = atOrigin(skeleton), onto = atOrigin(body);
        const Pose wanted = atOrigin(from, pose);
        Pose restWorld = from.toWorld(from.restPose()), posedWorld = from.toWorld(wanted),
             out = onto.restPose(), targetRest = onto.toWorld(out);

        std::map<std::string, int> byName;
        for (size_t i = 0; i < from.bones.size(); ++i) {
            byName.emplace(canonicalBoneName(from.bones[i].name), int(i));
        }

        auto match = [&](size_t i) {
            int m = from.find(onto.bones[i].name);
            if (m >= 0) {
                return m;
            }

            auto it = byName.find(canonicalBoneName(onto.bones[i].name));
            return it == byName.end() ? -1 : it->second;
        };

        auto height = [](const Pose& w) {
            float h = 0;
            for (auto& transform : w) {
                h = std::max(h, transform.translation.z);
            }
            return std::max(h, 1e-3f);
        };

        float scale = height(targetRest) / height(restWorld);
        if (std::fabs(scale - 1) < 1e-3f) {
            scale = 1;
        }

        // Rigs rest differently: arms out, down, or in between. Turning each limb to rest along the source's makes
        // hands and feet end up in the same places, not just turn by the same amount.
        auto limb = [](const Skeleton& source, const Pose& rest, int i, Vec3& along) {
            static const std::map<std::string, std::string> next = {{"upperarm", "forearm"},
                {"forearm", "hand"}, {"thigh", "calf"}, {"calf", "foot"}};

            const std::string n = canonicalBoneName(source.bones[size_t(i)].name);
            auto it = next.find(n.substr(0, n.find('.')));
            if (it == next.end()) {
                return false;
            }

            for (size_t c = size_t(i) + 1; c < source.bones.size(); ++c) {
                if (source.bones[c].parent == i && canonicalBoneName(source.bones[c].name).starts_with(it->second)) {
                    along = rest[c].translation - rest[size_t(i)].translation;
                    return length(along) > .01f;
                }
            }

            return false;
        };

        std::vector<Quat> rotations(onto.bones.size());
        for (size_t i = 0; i < onto.bones.size(); ++i) {
            int origin = match(i), parent = onto.bones[i].parent;
            Quat parentRotation = parent < 0 ? Quat{} : rotations[parent];
            if (origin < 0) {
                rotations[i] = normalize(parentRotation * out[i].rotation);
                continue;
            }

            Vec3 along, targetAlong;
            const Quat even = limb(onto, targetRest, int(i), along) && limb(
                from,
                restWorld,
                origin,
                targetAlong
                ) ? fromTo(along, targetAlong) : Quat{};

            rotations[i] = normalize(
                posedWorld[origin].rotation * restWorld[origin].rotation.conjugate() * even
                * targetRest[i].rotation
            );

            out[i].rotation = normalize(parentRotation.conjugate() * rotations[i]);
            out[i].scale = onto.bones[i].rest.scale * wanted[origin].scale
                * Vec3{1 / from.bones[origin].rest.scale.x,
                       1 / from.bones[origin].rest.scale.y,
                       1 / from.bones[origin].rest.scale.z};

            int mp = from.bones[origin].parent;
            Vec3 off = wanted[origin].translation - from.bones[origin].rest.translation;

            if (length(off) > 1e-5f) {
                if (mp >= 0) {
                    off = rotate(restWorld[mp].rotation, off);
                }

                off = off * scale;
                if (parent >= 0) {
                    off = rotate(targetRest[parent].rotation.conjugate(), off);
                }

                out[i].translation = onto.bones[i].rest.translation + off;
            }
        }

        if (placed(body)) {
            out[0] = body.bones[0].rest;
        }

        return out;
    }
}   // namespace bb
