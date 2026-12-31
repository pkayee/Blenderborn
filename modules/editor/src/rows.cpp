#include "rows.h"

namespace bb {
    const char* partName(BodyPart part) {
        static const char* const names[] = {"Position", "Head and face", "Torso", "Left arm", "Right arm", "Left leg",
                                            "Right leg", "Weapons", "Other", "Props and world"};
        return names[int(part)];
    }

    BodyPart partOf(const Track& track) {
        if (track.isShape) {
            return BodyPart::Stage;
        }
        if (track.target == kPlaceBone) {
            return BodyPart::Position;
        }
        if (track.target.starts_with("face:")) {
            return BodyPart::Head;
        }

        if (track.target == kArmedTrack || track.target == "WEAPON" || track.target == "SHIELD"
            || track.target.starts_with("Weapon")) {
            return BodyPart::Weapons;
        }

        std::string name = canonicalBoneName(track.target);
        char side = 0;

        if (name.size() > 2 && name[name.size() - 2] == '.') {
            side = name.back();
            name.resize(name.size() - 2);
        } else {
            // Creatures: Canine_LFrontLeg1, HorseRPhalanx.
            const size_t u = track.target.find('_');
            const char c = u != std::string::npos && u + 2 < track.target.size() && track.target[u + 2] >= 'A'
                && track.target[u + 2] <= 'Z' ? track.target[u + 1] : 0;
            side = c == 'L' ? 'l' : c == 'R' ? 'r'
                : 0;
        }

        auto has = [&](std::initializer_list<const char*> words) {
            for (auto* w : words) {
                if (name.find(w) != name.npos) {
                    return true;
                }
            }

            return false;
        };

        if (side && has({"magicnode"})) {
            return side == 'l' ? BodyPart::LeftArm : BodyPart::RightArm;
        }
        if (has({"head", "neck", "jaw", "ear", "eye", "tongue"}) && !has({"forearm", "rear"})) {
            return BodyPart::Head;
        }
        if (side && has({"thigh", "calf", "foot", "toe", "leg", "paw", "phalanx", "hoof"})) {
            return side == 'l' ? BodyPart::LeftLeg : BodyPart::RightLeg;
        }
        if (side && has({"arm", "clavicle", "hand", "finger", "wing", "thumb", "pauldron"})) {
            return side == 'l' ? BodyPart::LeftArm : BodyPart::RightArm;
        }
        if (has({"spine", "pelvis", "com", "root", "chest", "ribcage"})) {
            return BodyPart::Torso;
        }

        return BodyPart::Other;
    }

    std::string familyName(const std::string& name) {
        if (name.find('|') != name.npos) {
            return name;   // a form ID
        }

        std::string family = name.substr(name.find_last_of("\\/") + 1);
        if (const size_t dot = family.rfind('.'); dot != family.npos && family.size() - dot <= 5) {
            family.resize(dot);
        }

        const std::string whole = family;
        auto end = [&](auto&& f) {
            while (!family.empty() && f(family.back())) {
                family.pop_back();
            }
        };

        end([](char c) { return c >= '0' && c <= '9'; });
        end([](char c) { return c == '_' || c == '-' || c == ' '; });
        if (family.empty()) {
            family = whole;
        }

        for (char& c : family) {
            if (c == '_') {
                c = ' ';
            }
        }

        return family.empty() ? "Unnamed" : family;
    }

    bool isVoice(const SoundCue& cue) {
        return !cue.text.empty() || (cue.lips && !cue.actor.empty());
    }
}   // namespace bb
