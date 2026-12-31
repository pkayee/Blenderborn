// What the parts of the Timeline and the Dope Sheet tell each other while one of them is drawn.
#pragma once
#include <map>
#include <set>

#include "blenderborn/editor/editor.h"
#include "rows.h"
#include "ui.h"

namespace bb {
    using namespace ui;

    constexpr ImU32 kKeyColor = IM_COL32(0xd6, 0xd8, 0xda, 255), kOutline = IM_COL32(20, 20, 20, 255);
    constexpr ImU32 kEffectColor = IM_COL32(0xe0, 0x70, 0x2c, 255), kSoundColor = IM_COL32(0x5c, 0xb8, 0x9a, 255),
                    kNoteColor = IM_COL32(0x8f, 0xb8, 0xa8, 255), kSkyColor = IM_COL32(0x7f, 0xa8, 0xe0, 255);
    constexpr const char* kNobody = "Nobody";   // the row of lines without a speaker

    // Something to click.
    struct TimelineHit {
        ImVec2 low, high, point;   // corners, and the point a box has to include
        bool on;   // selected
        bool* one = nullptr;   // a note, effect, sound or camera key. Else every key of a row on one frame
        size_t row = 0;
        int slot = 0;
        float weight = 0;   // strips: their length. The shortest one under the mouse wins
        float gap = 1e9f;   // keys: pixels to the next one
        bool trims = false;   // its ends can be dragged
    };
    // How the start of a row looks.
    struct RowLook {
        int indent = 0;
        ImU32 color = kText;
        bool folds = false, open = false, on = false;
        size_t count = 0, of = 0;
        int muted = -1;
        bool loud = false;
    };
    struct RowMark {
        float x;
        bool on;
        bool* one;
        int slot;
    };
    struct RowStrip {
        float from, to;   // frames
        bool* on;
        std::string text, who;
        ImU32 color;
        bool muted = false;
        const SoundCue* cue = nullptr;
        int line = 0;   // among those of the same kind that overlap
        bool alone = true;   // nothing else at the same time
    };
    struct RowFamily {
        std::string name;
        std::vector<size_t> strips;
        int lines = 1;
    };
    // All voices, sounds or effects.
    struct RowSection {
        std::string id;
        std::vector<RowStrip> strips;
        bool words = false;   // each says something else, so it is written on them also below their own row
        std::vector<RowFamily> kinds = {};
        bool people = id == "voice", open = false;
    };

    struct TimelineFrame {
        Area& area;
        KeysState& keys;
        const bool dope;
        const float rulerHeight = scaled(24), bar = scaled(14), thin = scaled(22), tall = scaled(32);
        float row = thin;   // sounds get more room, to show how loud they are
        ImVec2 origin, size;   // without the bar below
        float side = 0, scrollWidth = 0;
        ImVec2 plot, plotSize;   // where the keys are
        bool hot = false, held = false, click = false, pan = false, onEdge = false, onNames = false;
        float pixelsPerFrame = 1;
        int slot0 = 0;   // the first hundredth of a frame that is looked at
        std::vector<char> slots;

        float y = 0;   // of the next row
        std::vector<TimelineHit> hits;
        std::vector<std::vector<FCurve*>> rows;
        std::vector<Track*> parts[size_t(BodyPart::Count)];
        float wanted = 0;   // height with everything open that opens by itself
        bool roomy = false;
        bool casting = false;   // lines are being dragged from one speaker to another

        std::string overRow, tooltip;
        bool overLine = false;   // the volume line of a selected sound
        bool overName = false, overArrow = false, overFolds = false, overMute = false, overVolume = false;
        TimelineHit* pointedAt = nullptr;
        int end = 0;   // of what is pointed at: -1 its start, 1 its end, 0 all of it

        TimelineFrame(Area& area, ImVec2 origin, ImVec2 size);
        bool fits() const;
        void beginRows();
        TimelineHit* under();

        float toX(float frame) const {
            return plot.x + (frame - keys.firstFrame) * pixelsPerFrame;
        }

        bool inSight() const {
            return y + row > origin.y + rulerHeight && y < origin.y + size.y;
        }
    };

    inline int slotOf(const Key& key) {
        return int(std::lround(key.frame * 100));
    }
}   // namespace bb
