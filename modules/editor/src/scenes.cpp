// Films that travel: bringing one to where the player stands, giving its roles to people who are there, and
// saving a copy for others.
#include <filesystem>

#include "ui.h"
#include "blenderborn/editor/editor.h"
#include "blenderborn/io/project.h"

namespace bb {
    using namespace ui;

    // How much of what a role moves another skeleton has. A horse cannot play a swordsman.
    static float suits(const std::vector<Track>& role, const Skeleton& skeleton) {
        std::set<std::string> have;
        for (auto& bone : skeleton.bones) {
            have.insert(canonicalBoneName(bone.name));
        }

        int all = 0, found = 0;
        for (auto& track : role) {
            if (!track.isShape && track.target[0] != '@' && !track.target.starts_with("face:")) {
                ++all;
                found += have.count(canonicalBoneName(track.target)) > 0;
            }
        }

        return all ? float(found) / float(all) : 1.f;
    }

    bool Editor::giveRole(size_t castIndex, const ActorInfo& to) {
        Skeleton skeleton;
        Pose now;
        if (!host.readActor(to.ref, skeleton, now)) {
            notify(to.name + " is not loaded right now.", true);
            return false;
        }

        const int was = document.activeCast;
        document.activate(-1);

        const bool fits = suits(document.cast[castIndex].tracks, skeleton) > .6f;
        if (fits) {
            recast(document, castIndex, to.ref, to.name, skeleton);
        }

        document.activate(was);
        if (!fits) {
            return false;
        }

        pending.clear();
        selected.clear();
        active.clear();

        return true;
    }

    void Editor::changeRole(size_t i, const ActorInfo& to) {
        const Document before = document;
        if (!giveRole(i, to)) {
            return notify(to.name + "'s body is too different for this role.", true);
        }

        history.push(before, "Change actor");
        host.releaseStage();
        scheduler.reset();
        changed();
    }

    bool Editor::playHere() {
        nearby = host.nearbyActors();
        Skeleton skeleton;

        Pose now;
        if (nearby.empty() || !host.readActor(nearby[0].ref, skeleton, now)) {
            notify("There is nobody here to play it. Load a save first.", true);
            return false;
        }

        if (document.cast.empty()) {
            notify("This film has no actors.", true);
            return false;
        }

        size_t lead = 0;
        for (size_t i = document.cast.size(); i-- > 0;) {
            if (document.cast[i].ref == "player") {
                lead = i;
            }
        }

        std::set<std::string> busy{"player"};
        if (!giveRole(lead, nearby[0])) {
            notify(nearby[0].name + "'s skeleton does not match this film.", true);
            return false;
        }

        std::string missing;
        for (size_t i = 0; i < document.cast.size(); ++i) {
            auto& ref = document.cast[i].ref;
            if (i == lead || isCopy(ref)) {
                continue;   // copies come along by themselves
            }

            // Whoever already has the role and is here keeps it.
            if (!ref.empty() && !busy.count(ref) && std::any_of(
                nearby.begin(),
                nearby.end(),
                [&](auto& n) {
                    return n.ref == ref;
                }
                )) {
                busy.insert(ref);
                continue;
            }

            bool cast = false;
            for (size_t n = 1; n < nearby.size() && n < 24 && !cast; ++n) {
                if (!busy.count(nearby[n].ref) && giveRole(i, nearby[n])) {
                    busy.insert(nearby[n].ref);
                    cast = true;
                }
            }

            if (!cast) {
                document.cast[i].ref.clear();
                missing += (missing.empty() ? "" : ", ") + document.cast[i].name;
            }
        }

        // The leading role starts exactly where the player stands, facing the same way.
        const Transform mark = document.actorPose(document.cast[lead].name, float(document.start))[0];
        auto yaw = [](Quat q) { const Vec3 nose = rotate(q, {0, 1, 0}); return std::atan2(-nose.x, nose.y); };
        document.stageHeading = yaw(now[0].rotation) - yaw(mark.rotation);
        document.stageOrigin = now[0].translation - rotate(
            axisAngle({0, 0, 1}, document.stageHeading),
            mark.translation
        );

        const Place place = host.place();
        document.stageName = place.name;
        document.stagePlace = place.area;
        document.portable = false;
        ++revision;

        if (!missing.empty()) {
            notify(
                "Nobody nearby can play " + missing
                + ". Bring someone here, then right-click the role in the Outliner.",
                true
            );
        }

        return true;
    }

    // Whether the film belongs somewhere the player is not. Further than this, the game has nothing loaded there.
    bool Editor::filmIsElsewhere() const {
        constexpr float kLoadedDistance = 8000;
        if (document.portable || document.cast.empty() || (document.stageName.empty() && document.stagePlace.empty())) {
            return false;
        }

        const Place here = host.place();
        const bool sameArea = document.stagePlace.empty() || here.area.empty() ? document.stageName == here.name
            : document.stagePlace == here.area;
        return !sameArea || length(document.stageOrigin - here.position) > kLoadedDistance;
    }

    void Editor::travelTo(const Place& destination) {
        if (filming() || recording) {
            return notify("Finish filming first.", true);
        }

        const Place here = host.place();
        if (!host.travel(destination)) {
            return notify(
                "There is no place called " + (destination.name.empty() ? "that" : destination.name)
                + " in this game. Is the mod that adds it missing?",
                true
            );
        }

        if (cameFrom.name.empty() && cameFrom.area.empty()) {
            cameFrom = here;
        }

        wantsQuit = true;   // the loading screen needs the game to itself. The film is open again afterwards
    }

    void Editor::arrived(bool safely) {
        scheduler.reset();
        if (!safely) {
            return notify("The game did not get there. Try again, or travel there yourself.", true);
        }

        notify("You are in " + host.place().name + ". File > Go back to where I was returns you.");
        noteWhoIsMissing();
    }

    void Editor::noteWhoIsMissing() {
        const std::vector<ActorInfo> present = host.nearbyActors();
        std::string missing;

        for (const CastMember& member : document.cast) {
            const auto plays = [&](const ActorInfo& someone) { return someone.ref == member.ref; };
            if (member.ref.empty() || member.ref == "player" || isCopy(member.ref)
                || std::any_of(present.begin(), present.end(), plays)) {
                continue;
            }

            missing += (missing.empty() ? "" : ", ") + member.name;
        }

        if (!missing.empty()) {
            notify(
                "Not here right now: " + missing
                +
                ". To let someone else play them, right-click their name in the Outliner and choose Give this role to."
            );
        }
    }

    // Asks what to do about a film that was set up somewhere else.
    void Editor::tripPopup() {
        if (offerTrip) {
            offerTrip = false;
            ImGui::OpenPopup("Somewhere else");
        }

        if (!ImGui::BeginPopupModal("Somewhere else", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }

        ImGui::Text("This film was set up in %s, and you are not there.", document.stageName.c_str());
        ImGui::PushTextWrapPos(scaled(430));
        ImGui::TextDisabled(
            "Going there really moves you, as fast travel does, and quests may notice. Save the game first if that matters. You can go back afterwards."
        );
        ImGui::PopTextWrapPos();
        ImGui::Spacing();

        if (ImGui::Button("Take me there")) {
            travelTo({document.stagePlace, document.stageName, document.stageOrigin, document.stageHeading});
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();
        if (ImGui::Button("Bring the film here")) {
            run("play_here");
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();
        if (ImGui::Button("Stay") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            noteWhoIsMissing();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    std::string Editor::portableCopy() const {
        Document film = document;
        film.portable = true;
        film.stageName.clear();
        film.stagePlace.clear();
        film.stageOrigin = {};
        film.stageHeading = 0;

        const bool player = std::any_of(film.cast.begin(), film.cast.end(), [](auto& c) { return c.ref == "player"; });
        for (size_t i = 0; i < film.cast.size(); ++i) {
            if (film.cast[i].ref != "player" && (!isCopy(film.cast[i].ref) || (!player && i == 0))) {
                film.cast[i].ref = !player && i == 0 ? "player" : "";
                film.cast[i].person.clear();
            }
        }

        return saveProject(film);
    }

    std::vector<std::string> Editor::projectsIn(const std::string& folder) const {
        std::vector<std::string> out;
        std::error_code problem;
        std::filesystem::create_directories(toPath(folder), problem);
        problem.clear();

        for (std::filesystem::directory_iterator it(toPath(folder), problem), end; !problem && it != end;
             it.increment(problem)) {
            if (it->path().extension() == ".bborn") {
                auto u8string = it->path().generic_u8string();
                out.emplace_back(u8string.begin(), u8string.end());
            }
        }

        std::sort(out.begin(), out.end());
        return out;
    }

    void Editor::renameActor(size_t i, const std::string& name) {
        const std::string was = document.cast[i].name;
        if (name.empty() || name == was) {
            return;
        }
        if (std::any_of(document.cast.begin(), document.cast.end(), [&](auto& c) { return c.name == name; })) {
            return notify("There already is a \"" + name + "\".", true);
        }

        edit("Rename");
        document.cast[i].name = name;

        for (auto& shape : document.shapes) {
            if (shape.attachActor == was) {
                shape.attachActor = name;
            }
            if (shape.ropeActor == was) {
                shape.ropeActor = name;
            }
        }

        for (auto& effect : document.vfx) {
            if (effect.actor == was) {
                effect.actor = name;
            }
        }

        for (auto& cue : document.sounds) {
            if (cue.actor == was) {
                cue.actor = name;
            }
        }
    }
}   // namespace bb
