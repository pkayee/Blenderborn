// A settings page in SKSE Menu Framework, when that mod is installed. Without it nothing changes: the same
// key can be set in Blenderborn's own Preferences.
#pragma once
#include "blenderborn/editor/editor.h"

namespace bb::menu_framework {
    void install(Editor& editor, void (*open)());   // call after kDataLoaded
    bool blocking();   // one of its windows is up and has the keyboard
    void allowHotkey(bool allowed);   // off while Blenderborn is open, so the two never overlap
}   // namespace bb::menu_framework
