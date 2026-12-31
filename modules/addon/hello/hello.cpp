// The smallest add-on that uses every kind of thing an add-on can add. Copy this folder to start your own.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "blenderborn_addon.h"

static const BB_Api* blenderborn;
static BB_Addon* self;
static float height = 20;
static int frames = 0;

// An operator: found with F3, and given another shortcut in Preferences > Shortcuts.
static void jump(void*) {
    int who = -1, start, end;
    float fps;
    for (int i = 0; i < blenderborn->actor_count(self); ++i) {
        BB_Actor actor{};
        actor.size = sizeof actor;
        if (blenderborn->actor(self, i, &actor) && actor.active) {
            who = i;
        }
    }

    blenderborn->range(self, &start, &end, &fps);

    // Find the hips, and key a jump of half a second at the playhead.
    char name[128];
    for (int bone = 0; bone < blenderborn->bone_count(self, who); ++bone) {
        BB_Transform transform;
        if (!blenderborn->bone(self, who, bone, name, sizeof name, nullptr) || !std::strstr(name, "[COM ]")) {
            continue;
        }

        const float at = blenderborn->frame(self);
        blenderborn->bone_at(self, who, bone, at, 0, &transform);
        blenderborn->begin_edit(self, "Jump");

        const float ground = transform.location[2];
        for (int i = 0; i <= 4; ++i) {
            transform.location[2] = ground + height * std::sin(3.14159f * float(i) / 4);
            blenderborn->key_bone(self, who, name, at + float(i) * fps / 8, &transform, BB_KEY_LOCATION);
        }

        return blenderborn->notify(self, "Jumped", 0);
    }
}

static int someone(void*) {
    return blenderborn->actor_count(self) > 0;
}

static void panel(const BB_Ui* ui, void*) {
    ui->text("This panel comes from an add-on.");
    if (ui->slider_float("Height", &height, 1, 100)) {
        char v[32];
        std::snprintf(v, sizeof v, "%g", double(height));
        blenderborn->set_setting(self, "height", v);   // remembered next time
    }

    ui->operator_button("hello.jump");
}

static void window(const BB_Ui* ui, void*) {
    char t[96];
    std::snprintf(t, sizeof t, "The playhead has moved %d times.", frames);
    ui->text(t);

    if (ui->wide_button("Open the Hello tab")) {
        blenderborn->show_workspace(self, "Hello");
    }
}

static void editor(const BB_Ui* ui, void*) {
    ui->heading("People in the film");
    for (int i = 0; i < blenderborn->actor_count(self); ++i) {
        BB_Actor actor{};
        actor.size = sizeof actor;
        blenderborn->actor(self, i, &actor);
        ui->push_id(i);

        if (ui->selectable(actor.name, actor.active)) {
            blenderborn->activate_actor(self, i);
        }

        ui->pop_id();
    }
}

static void menu(const BB_Ui* ui, void*) {
    if (ui->menu_item("Say hello", nullptr, 1)) {
        blenderborn->notify(self, "Hello, Dragonborn!", 0);
        blenderborn->show_window(self, "hello.window", 1);
    }
}

BB_ADDON int blenderborn_register(const BB_Api* api, BB_Addon* me) {
    blenderborn = api;
    self = me;
    char v[32];

    if (blenderborn->setting(self, "height", v, sizeof v)) {
        height = float(std::atof(v));
    }

    blenderborn->add_operator(
        self,
        "hello.jump",
        "Make the active actor jump",
        BB_CONTEXT_GLOBAL,
        "Ctrl Shift J",
        jump,
        someone,
        nullptr
    );

    blenderborn->add_panel(self, "hello.panel", "Hello", BB_SPACE_PROPERTIES, panel, nullptr, nullptr);
    blenderborn->add_editor(self, "hello.people", "Hello People", editor, nullptr);
    blenderborn->add_window(self, "hello.window", "Hello", 320, 160, window, nullptr);

    blenderborn->add_workspace(
        self,
        "Hello",
        "columns 0.75 (rows 0.75 View Timeline) (rows 0.4 hello.people Properties)"
    );

    blenderborn->add_menu(self, "Hello", menu, nullptr);
    blenderborn->add_handler(self, BB_ON_FRAME_CHANGE, [](void*) { ++frames; }, nullptr);
    return 1;
}
