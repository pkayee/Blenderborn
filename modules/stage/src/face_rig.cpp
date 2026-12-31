#include "blenderborn/stage/face_rig.h"

#include <algorithm>

namespace bb {
    namespace {
        // The shape for each way it can go, and how far the skin moves there with the shape at full strength.
        struct Way {
            const char* less = nullptr, * more = nullptr;
            float reach = 0;
        };
        struct Def {
            const char* name;
            FaceHandle other;
            Way x, z;
        };
        using FacePart = FaceHandle;
        const Def kDefs[kHandles] = {
            {"Nose: turns the head", FacePart::Nose, {}, {}},
            {"Jaw", FacePart::Jaw, {}, {"BigAah", nullptr, 2.4f}},
            {"Upper lip", FacePart::UpperLip, {}, {"BMP", "Expression: Disgust", .7f}},
            {"Lower lip", FacePart::LowerLip, {}, {"Eh", "FV", .8f}},
            {"Corner of the mouth, left", FacePart::CornerR, {"Eee", "OohQ", 1},
             {"Expression: Sad", "Expression: Happy", .9f}},
            {"Corner of the mouth, right", FacePart::CornerL, {"OohQ", "Eee", 1},
             {"Expression: Sad", "Expression: Happy", .9f}},
            {"Brow, left", FacePart::BrowR, {nullptr, "BrowInLeft", .7f}, {"BrowDownLeft", "BrowUpLeft", 1}},
            {"Brow, right", FacePart::BrowL, {"BrowInRight", nullptr, .7f}, {"BrowDownRight", "BrowUpRight", 1}},
            {"Eyelid, left", FacePart::LidR, {}, {"BlinkLeft", nullptr, 1.2f}},
            {"Eyelid, right", FacePart::LidL, {}, {"BlinkRight", nullptr, 1.2f}},
            {"Under the eye, left", FacePart::UnderEyeR, {}, {nullptr, "SquintLeft", .6f}},
            {"Under the eye, right", FacePart::UnderEyeL, {}, {nullptr, "SquintRight", .6f}},
            {"Eyes", FacePart::EyeR, {"LookLeft", "LookRight", .9f}, {"LookDown", "LookUp", .7f}},
            {"Eyes", FacePart::EyeL, {"LookLeft", "LookRight", .9f}, {"LookDown", "LookUp", .7f}},
        };
        float scaleOf(const FaceMarks& marks) {
            return std::clamp(marks.gap / 2.2f, .3f, 5.f);
        }

        // Halfway down, the jaw is at the ordinary "ah". From there it drops into the wide one.
        float jaw(const FaceGet& get) {
            return clamp01(get("Aah") / 2 + get("BigAah"));
        }

        float value(const Way& w, const FaceGet& get) {
            return (w.more ? get(w.more) : 0) - (w.less ? get(w.less) : 0);
        }

        void put(const Way& w, float v, const FaceSet& set) {
            if (w.less) {
                set(w.less, clamp01(-v));
            }
            if (w.more) {
                set(w.more, clamp01(v));
            }
        }
    }   // namespace

    const char* handleName(FaceHandle handle) {
        return kDefs[int(handle)].name;
    }

    FaceHandle otherSide(FaceHandle handle) {
        return kDefs[int(handle)].other;
    }

    std::vector<const char*> handleSliders(FaceHandle handle) {
        std::vector<const char*> names;
        if (handle == FaceHandle::Jaw) {
            names.push_back("Aah");
        }

        for (auto& w : {kDefs[int(handle)].x, kDefs[int(handle)].z}) {
            for (auto* n : {w.less, w.more}) {
                if (n) {
                    names.push_back(n);
                }
            }
        }

        return names;
    }

    Pull handlePull(FaceHandle handle, const FaceMarks& marks, const FaceGet& get) {
        const Def& d = kDefs[int(handle)];
        const float k = scaleOf(marks);
        if (handle == FaceHandle::Jaw) {
            return {0, -jaw(get) * d.z.reach * k};
        }

        return {value(d.x, get) * d.x.reach * k, value(d.z, get) * d.z.reach * k};
    }

    void pullHandle(FaceHandle handle, const FaceMarks& marks, Pull to, const FaceSet& set) {
        const Def& definition = kDefs[int(handle)];
        const float scale = scaleOf(marks);
        if (handle == FaceHandle::Jaw) {
            const float v = clamp01(-to.z / (definition.z.reach * scale));
            set("BigAah", clamp01(v * 2 - 1));
            return set("Aah", v < .5f ? v * 2 : 2 - v * 2);
        }

        if (definition.x.reach > 0) {
            put(definition.x, to.x / (definition.x.reach * scale), set);
        }
        if (definition.z.reach > 0) {
            put(definition.z, to.z / (definition.z.reach * scale), set);
        }
    }

    Vec3 handleAt(FaceHandle handle, const FaceMarks& marks, const FaceGet& get) {
        const float scale = scaleOf(marks), lips = std::max(marks.eyes.y + 1.9f * scale, marks.mouth.y + .8f * scale);
        const Pull pull = handlePull(handle, marks, get);
        const float open = jaw(get) * 2.4f * scale;

        const Vec3 moved{pull.x, 0, pull.z};
        switch (handle) {
            case FacePart::Nose:
                return {0, marks.eyes.y + 3.2f * scale, marks.eyes.z * .5f + marks.mouth.z * .5f};
            case FacePart::Jaw:
                return Vec3{0, lips - .4f * scale, marks.mouth.z - 2.3f * scale} + moved;
            case FacePart::UpperLip:
                return Vec3{0, lips, marks.mouth.z + .45f * scale} + moved;
            case FacePart::LowerLip:
                return Vec3{0, lips, marks.mouth.z - .45f * scale - open * .8f} + moved;
            case FacePart::CornerL:
                return Vec3{-1.7f * scale, lips - .8f * scale, marks.mouth.z - open * .3f} + moved;
            case FacePart::CornerR:
                return Vec3{1.7f * scale, lips - .8f * scale, marks.mouth.z - open * .3f} + moved;
            case FacePart::BrowL:
                return Vec3{-marks.gap * 1.05f, marks.eyes.y + 1.6f * scale, marks.brows.z} + moved;
            case FacePart::BrowR:
                return Vec3{marks.gap * 1.05f, marks.eyes.y + 1.6f * scale, marks.brows.z} + moved;
            case FacePart::LidL:
                return Vec3{-marks.gap, marks.eyes.y + 1.3f * scale, marks.eyes.z + .75f * scale} + moved;
            case FacePart::LidR:
                return Vec3{marks.gap, marks.eyes.y + 1.3f * scale, marks.eyes.z + .75f * scale} + moved;
            case FacePart::UnderEyeL:
                return Vec3{-marks.gap, marks.eyes.y + 1.2f * scale, marks.eyes.z - .95f * scale} + moved;
            case FacePart::UnderEyeR:
                return Vec3{marks.gap, marks.eyes.y + 1.2f * scale, marks.eyes.z - .95f * scale} + moved;
            case FacePart::EyeL:
                return Vec3{-marks.gap, marks.eyes.y + 1.2f * scale, marks.eyes.z} + moved * .6f;
            default:
                return Vec3{marks.gap, marks.eyes.y + 1.2f * scale, marks.eyes.z} + moved * .6f;
        }
    }
}   // namespace bb
