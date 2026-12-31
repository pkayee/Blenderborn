// Finds, switches on and hosts add-ons. What an add-on may do is in modules/addon/include/blenderborn_addon.h.
#pragma once
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "blenderborn/stage/host.h"
#include "blenderborn_addon.h"

namespace bb {
    class Editor;
    struct Area;
}   // namespace bb

// One add-on, on or off. The type is part of the C interface, which is why it is not in the namespace.
struct BB_Addon {
    bb::Editor* editor = nullptr;
    // From addon.json
    std::string id, name, version, author, description, category, website, folder, library;
    int api = 0;
    std::string problem;   // why it is not running
    void* handle = nullptr;
    BB_Register start = nullptr;
    BB_Unregister stop = nullptr;
    bool on = false;
    // Everything it added
    struct Panel {
        std::string id, label;
        BB_Space space;
        BB_Draw draw;
        BB_Poll poll;
        void* user;
    };
    struct View {
        std::string id, label;
        BB_Draw draw;
        void* user;
        float width = 0, height = 0;
        bool shown = false, front = false;
    };
    struct Tab {
        std::string name, layout;
    };
    struct Menu {
        std::string menu;
        BB_Draw draw;
        void* user;
    };
    struct Handler {
        BB_Event event;
        BB_Run run;
        void* user;
    };
    std::vector<Panel> panels;
    std::vector<View> editors, windows;
    std::vector<Tab> tabs;
    std::vector<Menu> menus;
    std::vector<Handler> handlers;
    std::set<std::string> released;   // actors it animates itself
    BB_World world = BB_WORLD_AS_SET;
    bool recording = false;
};

namespace bb {
    class Addons {
    public:
        explicit Addons(Editor& editor)
            : editor_(editor) {}

        ~Addons();
        void find(const std::string& folder);   // reads the manifests only. No code runs
        bool enable(const std::string& id, bool remember = true);
        void disable(const std::string& id, bool remember = true);
        void start(const std::vector<std::string>& enabled);   // at startup
        BB_Addon* get(const std::string& id);
        std::vector<std::unique_ptr<BB_Addon>> all;

        void emit(BB_Event event);
        void panels(BB_Space space);
        void menu(const std::string& name);   // entries in a built-in menu
        std::vector<std::string> ownMenus() const;   // new top-level menus
        void windows();
        bool drawEditor(const std::string& id);   // false if nobody provides it
        BB_Addon::View* view(const std::string& id);
        const BB_Addon::Tab* tab(const std::string& name) const;
        void preferences();
        bool released(const std::string& actor) const;
        BB_World world() const;

    private:
        void call(BB_Addon& addon, const std::string& id, BB_Draw draw, void* user);
        void clean(BB_Addon& addon);
        Editor& editor_;
        std::string folder_, marker_, filter_, open_;
    };
    // The interface, filled in. For add-ons built into tests as well as for DLLs.
    const BB_Api* addonApi();
}   // namespace bb
