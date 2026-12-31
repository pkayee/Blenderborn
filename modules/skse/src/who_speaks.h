// Works out from a line's conditions whether someone could ever say it, by who they are. What depends on the moment,
// such as how far a quest is, stays unknown and does not rule a line out.
#pragma once
#include <vector>

namespace bb {
    enum class Know { No,
                      Yes,
                      Unknown };
    struct SpeakerTest {
        Know is = Know::Unknown;
        bool orNext = false;   // joined to the next one with OR. All else is AND, and OR binds tighter, as in the Creation Kit
        bool byName = false;   // asks for one certain person
    };
    struct Speaks {
        bool possible = true, theirs = false;
    };   // theirs: written for this person
    inline Speaks speaks(const std::vector<SpeakerTest>& tests) {
        Speaks speaks;
        for (size_t i = 0; i < tests.size();) {
            Know group = Know::No;
            bool named = true, me = false;

            for (bool more = true; more && i < tests.size(); ++i) {
                const auto& test = tests[i];
                if (test.is == Know::Yes) {
                    group = Know::Yes;
                } else if (test.is == Know::Unknown && group == Know::No) {
                    group = Know::Unknown;
                }

                named &= test.byName;
                me |= test.byName && test.is == Know::Yes;
                more = test.orNext;
            }

            if (group == Know::No) {
                speaks.possible = false;
            }
            if (named && me) {
                speaks.theirs = true;
            }
        }

        if (!speaks.possible) {
            speaks.theirs = false;
        }

        return speaks;
    }
}   // namespace bb
