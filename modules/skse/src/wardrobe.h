// Dresses actors for the film. Whatever is put on them is taken away again, and what they wore goes back on, when
// Blenderborn closes and before the game saves.
#pragma once
#include "pch.h"

#include <map>

namespace bb {
    class Wardrobe {
    public:
        using Clothes = std::vector<RE::TESObjectARMO*>;
        static Clothes worn(RE::Actor* actor);   // without shields
        static void expand(RE::TESForm* form, Clothes& out);   // an outfit becomes what is in it
        void dress(const std::string& ref, RE::Actor* actor, const Clothes* wear);   // null: their own. Takes effect a moment later
        void giveBack(bool forNow);   // at once. For now: putBackOn() dresses them again
        void watch();   // every frame while Blenderborn is open
        std::string problem;   // for the user. Whoever shows it clears it
        bool putBackOn();   // true if there was something to do

    private:
        struct Dressed {
            RE::ActorHandle who;
            Clothes own, lent, now;
            int wait = 0, tries = 0;   // frames until check(), and how often it had to help
        };
        static void change(Dressed& dressed, const Clothes& wear, bool forced);
        static void undo(Dressed& dressed);
        void check(const std::string& ref, Dressed& dressed);   // whether everything came off
        static constexpr int kUntilCheck = 12;
        std::map<std::string, Dressed> all_;
        std::map<std::string, std::pair<RE::ActorHandle, Clothes>> later_;
        std::shared_ptr<int> era_ = std::make_shared<int>(0);   // changes still on their way when everything is given back do not count
    };
}   // namespace bb
