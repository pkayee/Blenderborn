// Visits everything that sits on the time axis with one callback: f(frame, selected, key or null).
#pragma once
#include "blenderborn/editor/editor.h"

namespace bb {
    template <class F>
    void Editor::eachKey(F&& action) {
        for (auto& track : document.tracks) {
            for (auto& c : track.curves) {
                for (auto& key : c.keys) {
                    action(key.frame, key.selected, &key);
                }
            }
        }

        for (auto& marker : document.markers) {
            action(marker.frame, marker.selected, static_cast<Key*>(nullptr));
        }
        for (auto& effect : document.vfx) {
            action(effect.frame, effect.selected, static_cast<Key*>(nullptr));
        }
        for (auto& cue : document.sounds) {
            action(cue.frame, cue.selected, static_cast<Key*>(nullptr));
        }
        for (auto& cameraKey : document.camera) {
            action(cameraKey.frame, cameraKey.selected, static_cast<Key*>(nullptr));
        }
    }
}   // namespace bb
