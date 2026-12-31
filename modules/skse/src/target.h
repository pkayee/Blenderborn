// Which Skyrim this DLL was built for, set by BLENDERBORN_SKYRIM in CMake. No engine headers, so it is tested.
#pragma once

#ifndef BB_SKYRIM_SE
    #define BB_SKYRIM_SE 1
    #define BB_SKYRIM_AE 1
    #define BB_SKYRIM_VR 1
#endif
#ifndef BB_SKYRIM_EXACT
    #define BB_SKYRIM_EXACT 0, 0, 0
#endif

namespace bb {
    struct SkyrimTarget {
        bool se = false, ae = false, vr = false;
        int exact[3] = {};   // all zero: any version of the families above
        // The fourth number only tells the shops apart (Steam, GOG), so it is not compared.
        constexpr bool accepts(int major, int minor, int build) const {
            if (exact[0]) {
                return major == exact[0] && minor == exact[1] && build == exact[2];
            }
            if (major != 1) {
                return false;
            }
            if (minor == 4) {
                return vr && build == 15;   // 1.4.15 is VR, the other 1.4s are early Special Edition
            }

            return minor == 5 ? se : minor >= 6 && ae;
        }
    };
    inline constexpr SkyrimTarget kTarget{BB_SKYRIM_SE != 0, BB_SKYRIM_AE != 0, BB_SKYRIM_VR != 0, {BB_SKYRIM_EXACT}};
}   // namespace bb
