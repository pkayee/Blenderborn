// Dresses the actors of a film. Modex knows every outfit and piece of clothing in the load order, Blenderborn puts
// them on and takes them off again. What everyone wears is kept in the project, so undo and reopening a film work.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "blenderborn_addon.h"
#include "modex_api.h"

namespace {
    const BB_Api* blenderborn;
    BB_Addon* self;
    modex::Interface* shop;

    using Clothes = std::vector<std::string>;   // refs
    struct Ware {
        uint32_t id;
        std::string name, plugin, search;
    };
    struct State {
        bool stocked = false;
        std::vector<Ware> outfits, pieces;
        char query[128] = "", lookName[64] = "";
        int kind = 0, part = 0, look = 0;
        std::string shownFor = "\n";
        std::vector<const Ware*> shown;
        size_t matches = 0;
        struct On {
            std::string value;
            uint32_t body = 0;
        };
        std::map<std::string, On> on;   // what we have asked Blenderborn to put on whom
    } state;

    const char* const kKinds[] = {"Outfits", "Single pieces"};
    struct Part {
        const char* name;
        uint32_t slots;
    };
    constexpr uint32_t slot(int n) {
        return 1u << (n - 30);
    }

    const Part kParts[] = {{"Anywhere", 0}, {"Head", slot(30) | slot(31) | slot(41) | slot(42) | slot(43)},
        {"Body", slot(32)}, {"Hands", slot(33) | slot(34)}, {"Feet", slot(37) | slot(38)},
        {"Neck", slot(35) | slot(45)}, {"Fingers", slot(36)}, {"Back and cloak", slot(40) | slot(46) | slot(47)}};

    std::string lower(std::string s) {
        for (char& c : s) {
            c = char(std::tolower((unsigned char)c));
        }
        return s;
    }

    std::vector<std::string> split(const std::string& s) {
        std::vector<std::string> pieces;
        for (size_t a = 0; a < s.size();) {
            const size_t b = std::min(s.find('\n', a), s.size());
            if (b > a) {
                pieces.push_back(s.substr(a, b - a));
            }
            a = b + 1;
        }

        return pieces;
    }

    std::string join(const Clothes& clothes) {
        std::string o;
        for (auto& i : clothes) {
            o += (o.empty() ? "" : "\n") + i;
        }
        return o;
    }

    // The project remembers "=" and one item per line for whoever was dressed, and nothing for those in their own clothes.
    bool wish(const std::string& ref, std::string& value) {
        static char b[16384];
        if (!blenderborn->project_data(self, ("wear:" + ref).c_str(), b, sizeof b)) {
            return false;
        }

        value = b;
        return !value.empty();
    }

    void wear(const std::string& ref, const Clothes* clothes, const char* what) {
        blenderborn->begin_edit(self, what);
        blenderborn->set_project_data(
            self,
            ("wear:" + ref).c_str(),
            clothes ? ("=" + join(*clothes)).c_str() : nullptr
        );
    }

    bool put(const std::string& ref, const std::string* value) {
        if (!value) {
            return blenderborn->dress(self, ref.c_str(), nullptr, -1);
        }

        const Clothes clothes = split(value->substr(1));
        std::vector<const char*> list;
        for (auto& i : clothes) {
            list.push_back(i.c_str());
        }

        return blenderborn->dress(self, ref.c_str(), list.data(), int(list.size()));
    }

    // Makes everyone wear what the project says. Undo, opening a film and new copies of people all end up here.
    void update(void*) {
        std::map<std::string, State::On> still;
        for (int i = 0; i < blenderborn->actor_count(self); ++i) {
            BB_Actor actor{};
            actor.size = sizeof actor;
            if (!blenderborn->actor(self, i, &actor) || !actor.ref[0]) {
                continue;
            }

            std::string want;
            const bool dressed = wish(actor.ref, want);

            auto had = state.on.find(actor.ref);
            if (!actor.loaded || actor.child) {
                if (had != state.on.end() && actor.loaded) {
                    still.insert(*had);
                }
                continue;
            }

            if (dressed) {
                if (had == state.on.end() || had->second.value != want || had->second.body != actor.form_id) {
                    put(actor.ref, &want);
                }
                still[actor.ref] = {want, actor.form_id};
            } else if (had != state.on.end()) {
                put(actor.ref, nullptr);
            }
        }

        for (auto& [ref, on] : state.on) {
            if (!still.count(ref)) {
                put(ref, nullptr);   // no longer in the film
            }
        }

        state.on = std::move(still);
    }

    void closed(void*) {
        state.on.clear();
    }   // Blenderborn has given everyone their clothes back

    bool findShop() {
        if (shop) {
            return true;
        }

        modex::Message message;
        if (blenderborn->send_message(self, modex::kPlugin, modex::kAsk, &message, sizeof(void*)) && message.get) {
            shop = static_cast<modex::Interface*>(message.get(1));
        }

        return shop != nullptr;
    }

    void stockUp() {
        auto load = [](modex::Cache from, bool clothes, std::vector<Ware>& to) {
            std::vector<modex::Form> all(shop->GetCachedForms(from, nullptr, 0));
            all.resize(
                std::min<size_t>(
                    all.size(),
                    shop->GetCachedForms(from, all.data(), uint32_t(all.size()))
                )
            );

            for (auto& form : all) {
                if (clothes && form.type != modex::kArmor) {
                    continue;
                }

                auto text = [](const char* s) { return std::string(s ? s : ""); };
                Ware ware{form.id, text(form.name).empty() ? text(form.editorId) : text(form.name),
                          text(form.plugin), ""};
                if (ware.name.empty()) {
                    continue;
                }

                ware.search = lower(ware.name + "\n" + text(form.editorId) + "\n" + ware.plugin);

                to.push_back(std::move(ware));
            }

            std::sort(
                to.begin(),
                to.end(),
                [](auto& a, auto& b) {
                    return a.name != b.name ? a.name < b.name : a.id < b.id;
                }
            );
        };

        load(modex::Cache::Outfit, false, state.outfits);
        load(modex::Cache::Item, true, state.pieces);
        state.stocked = true;
    }

    void search() {
        const std::string wanted = lower(state.query),
                          key = wanted + "\n" + std::to_string(state.kind) + std::to_string(state.part);
        if (key == state.shownFor) {
            return;
        }

        state.shownFor = key;
        state.shown.clear();
        state.matches = 0;
        std::vector<std::string> words;

        std::string word;
        for (char c : wanted + " ") {
            if (c != ' ') {
                word += c;
            } else if (!word.empty()) {
                words.push_back(word);
                word.clear();
            }
        }

        for (auto& ware : state.kind ? state.pieces : state.outfits) {
            if (!std::all_of(
                words.begin(),
                words.end(),
                [&](auto& x) {
                    return ware.search.find(x) != ware.search.npos;
                }
                )) {
                continue;
            }

            if (state.kind && state.part) {
                BB_Item item{};
                item.size = sizeof item;
                if (!blenderborn->item(self, nullptr, ware.id, &item) || !(item.slots & kParts[state.part].slots)) {
                    continue;
                }
            }

            if (++state.matches <= 300) {
                state.shown.push_back(&ware);
            }
        }
    }

    bool look(const std::string& ref, BB_Item& item) {
        item = {};
        item.size = sizeof item;
        return blenderborn->item(self, ref.c_str(), 0, &item);
    }

    // One more piece, in place of whatever covers the same parts.
    Clothes with(const Clothes& now, const BB_Item& add) {
        Clothes clothes;
        for (auto& r : now) {
            if (BB_Item item; look(r, item) && !item.is_outfit && !(item.slots & add.slots)) {
                clothes.push_back(r);
            }
        }

        clothes.push_back(add.ref);
        return clothes;
    }

    std::vector<std::string> looks() {
        static char b[8192];
        return blenderborn->setting(self, "looks", b, sizeof b) ? split(b) : std::vector<std::string>{};
    }

    void draw(const BB_Ui* ui, void*) {
        BB_Actor who{};
        int count = blenderborn->actor_count(self), active = -1;

        std::vector<std::string> names;
        for (int i = 0; i < count; ++i) {
            BB_Actor actor{};
            actor.size = sizeof actor;
            blenderborn->actor(self, i, &actor);
            names.push_back(actor.name);

            if (actor.active) {
                active = i;
                who = actor;
            }
        }

        if (active < 0) {
            return ui->text("Add an actor to the film first: Add > Actor.");
        }

        std::vector<const char*> list;
        for (auto& n : names) {
            list.push_back(n.c_str());
        }
        if (int i = active; ui->combo("Actor", &i, list.data(), count)) {
            return blenderborn->activate_actor(self, i);
        }
        if (who.child) {
            return ui->text("Children keep their own clothes.");
        }
        if (!who.loaded) {
            return ui->text("This actor is not here right now.");
        }

        std::string value;
        const bool dressed = wish(who.ref, value);
        Clothes now;

        std::vector<BB_Item> items(48);
        for (auto& item : items) {
            item.size = sizeof item;
        }

        if (dressed) {
            for (auto& r : split(value.substr(1))) {
                now.push_back(r);
            }
        } else {
            items.resize(size_t(blenderborn->worn(self, who.ref, items.data(), int(items.size()))));
            for (auto& item : items) {
                now.push_back(item.ref);
            }
        }

        ui->heading(dressed ? "Wearing" : "Wearing their own clothes");
        if (now.empty()) {
            ui->label("Nothing");
        }

        for (size_t k = 0; k < now.size(); ++k) {
            BB_Item item{};
            const bool known = look(now[k], item);
            ui->push_id(int(k));

            if (ui->button("Take off")) {
                // A piece of a whole outfit: from here on it is a list of pieces.
                Clothes clothes = now;
                clothes.erase(clothes.begin() + long(k));
                wear(who.ref, &clothes, "Take off");
            }

            ui->same_line();
            ui->label(known ? item.name : (now[k] + " (missing)").c_str());
            ui->pop_id();
        }

        ui->begin_disabled(!dressed);
        if (ui->button("Back to their own")) {
            wear(who.ref, nullptr, "Own clothes");
        }

        ui->end_disabled();
        ui->same_line();
        if (ui->button("Take everything off")) {
            Clothes none;
            wear(who.ref, &none, "Undress");
        }

        if (ui->section("Saved looks", 0)) {
            auto saved = looks();
            ui->input_text("Name", state.lookName, sizeof state.lookName, "For example: Winter travel");
            ui->begin_disabled(!state.lookName[0] || now.empty());

            if (ui->button("Save what they wear")) {
                const std::string lookName = state.lookName;
                if (std::find(saved.begin(), saved.end(), lookName) == saved.end()) {
                    saved.push_back(lookName);
                }

                blenderborn->set_setting(self, "looks", join(saved).c_str());

                blenderborn->set_setting(self, ("look:" + lookName).c_str(), join(now).c_str());
                blenderborn->notify(self, ("Saved \"" + lookName + "\"").c_str(), 0);
                state.lookName[0] = 0;
            }

            ui->end_disabled();
            for (size_t k = 0; k < saved.size(); ++k) {
                ui->push_id(1000 + int(k));
                if (ui->button("Wear")) {
                    static char b[16384];
                    if (blenderborn->setting(self, ("look:" + saved[k]).c_str(), b, sizeof b)) {
                        const Clothes clothes = split(b);
                        wear(who.ref, &clothes, "Wear a saved look");
                    }
                }

                ui->same_line();
                if (ui->button("Delete")) {
                    blenderborn->set_setting(self, ("look:" + saved[k]).c_str(), nullptr);
                    saved.erase(saved.begin() + long(k));

                    blenderborn->set_setting(self, "looks", saved.empty() ? nullptr : join(saved).c_str());
                    ui->pop_id();
                    break;
                }

                ui->same_line();
                ui->label(saved[k].c_str());
                ui->pop_id();
            }
        }

        ui->heading("Choose from your load order");
        if (!findShop()) {
            return ui->text(
                "This list comes from Modex, which is not installed, or is too old to talk to other mods. Install Modex 3 or newer, and start the game again."
            );
        }

        if (!shop->IsDataReady()) {
            return ui->text("Modex is still reading your load order. This fills in by itself.");
        }
        if (!state.stocked) {
            stockUp();
        }

        ui->combo("Show", &state.kind, kKinds, 2);
        if (state.kind) {
            const char* parts[std::size(kParts)];
            for (size_t i = 0; i < std::size(kParts); ++i) {
                parts[i] = kParts[i].name;
            }
            ui->combo("Worn on", &state.part, parts, int(std::size(kParts)));
        }

        ui->input_text("Find", state.query, sizeof state.query, "Name, editor ID or plugin");
        search();
        char head[96];

        std::snprintf(
            head,
            sizeof head,
            state.matches > state.shown.size() ? "The first %d of %d. Search for less." : "%d found",
            int(state.shown.size()),
            int(state.matches)
        );

        ui->label(head);
        ui->begin_list("wares", 0);

        for (size_t k = 0; k < state.shown.size(); ++k) {
            const Ware& ware = *state.shown[k];
            ui->push_id(int(k));

            if (ui->selectable(ware.name.c_str(), 0)) {
                BB_Item item{};
                item.size = sizeof item;
                if (blenderborn->item(self, nullptr, ware.id, &item)) {
                    const Clothes clothes = item.is_outfit ? Clothes{item.ref} : with(now, item);
                    wear(who.ref, &clothes, "Dress");
                }
            }

            ui->tooltip((ware.name + "\n" + ware.plugin).c_str());
            ui->pop_id();
        }

        ui->end_list();
    }
}   // namespace

BB_ADDON int blenderborn_register(const BB_Api* api, BB_Addon* me) {
    blenderborn = api;
    self = me;
    shop = nullptr;
    state = {};

    if (!BB_HAS(api, dress)) {
        api->notify(me, "Wardrobe needs Blenderborn 0.5.1 or newer.", 1);
        return 0;
    }

    api->add_editor(me, "wardrobe.editor", "Wardrobe", draw, nullptr);
    api->add_window(me, "wardrobe.window", "Wardrobe", 420, 640, draw, nullptr);
    api->add_operator(
        me,
        "wardrobe.open",
        "Change an actor's clothes",
        BB_CONTEXT_GLOBAL,
        nullptr,
        [](void*) {
            blenderborn->show_window(self, "wardrobe.window", 1);
        },
        nullptr,
        nullptr
    );

    api->add_panel(
        me,
        "wardrobe.panel",
        "Clothes",
        BB_SPACE_PROPERTIES,
        [](const BB_Ui* ui, void*) {
            ui->operator_button("wardrobe.open");
        },
        [](void*) { return int(blenderborn->actor_count(self) > 0); },
        nullptr
    );

    api->add_menu(
        me,
        "Window",
        [](const BB_Ui* ui, void*) {
            if (ui->menu_item("Wardrobe", nullptr, 1)) {
                blenderborn->show_window(self, "wardrobe.window", 1);
            }
        },
        nullptr
    );

    api->add_handler(me, BB_ON_UPDATE, update, nullptr);
    api->add_handler(me, BB_ON_STAGE_CLOSED, closed, nullptr);
    return 1;
}

BB_ADDON void blenderborn_unregister(const BB_Api*, BB_Addon*) {
    for (auto& [ref, on] : state.on) {
        put(ref, nullptr);
    }
    state = {};
}
