#include "blenderborn/stage/view_scheduler.h"

#include <algorithm>
#include <iterator>

namespace bb {
    void ViewScheduler::pass(float seconds) {
        for (auto& taken : have_) {
            taken.second.age += seconds;
        }
    }

    void ViewScheduler::lost(int slot) {
        if (auto found = have_.find(slot); found != have_.end()) {
            found->second.lost = true;
        }
    }

    bool ViewScheduler::isDue(const Shot& shot) const {
        constexpr float kLater[] = {1, 3, 8};   // seconds after the last one
        constexpr float kAlive = 1.5f;

        const auto found = have_.find(shot.slot);
        if (found == have_.end()) {
            return false;
        }

        const Taken& taken = found->second;
        if (taken.lost) {
            return taken.age >= .5f;
        }
        if (shot.active || shot.ghost) {
            return false;
        }

        const bool more = taken.again < int(std::size(kLater));
        return (more && taken.age >= kLater[taken.again]) || (isAlive && taken.age >= kAlive);
    }

    const ViewScheduler::Shot* ViewScheduler::next(bool playing) {
        if (wanted_.empty()) {
            inFlight_ = false;
            return nullptr;
        }

        const Shot* pick = nullptr;
        const Shot* active = nullptr;
        for (auto& shot : wanted_) {
            if (shot.active && !shot.ghost) {
                active = &shot;
            }
        }

        auto stale = [&](const Shot& shot) {
            auto i = have_.find(shot.slot); return i == have_.end() || i->second.key != shot.key;
        };

        if (playing && playsAll) {
            // One after another, whatever they had before.
            for (auto& shot : wanted_) {
                if (isWaiting_ && shot.slot == current_.slot && !shot.ghost) {
                    pick = &shot;
                }
            }

            for (size_t i = 0; i < wanted_.size() && !pick; ++i) {
                const Shot& shot = wanted_[(turn_ + i) % wanted_.size()];
                if (!shot.ghost) {
                    pick = &shot;
                    turn_ = (turn_ + i + 1) % wanted_.size();
                }
            }

            if (pick) {
                if (pick->slot != current_.slot) {
                    settle_ = playSettle;
                }

                isWaiting_ = true;
                looking_ = -1;
                current_ = *pick;
                inFlight_ = true;

                return &current_;
            }
        }

        // Finish the picture in progress, unless its view went away or the user is waiting for another.
        if (!(active && stale(*active) && active->slot != current_.slot)) {
            for (auto& shot : wanted_) {
                if (shot.slot == current_.slot && stale(shot)) {
                    pick = &shot;
                }
            }
        }

        if (!pick && active && (playing || stale(*active))) {
            pick = active;
        }

        if (!pick && !playing) {
            for (size_t i = 0; i < wanted_.size() && !pick; ++i) {
                const Shot& shot = wanted_[(turn_ + i) % wanted_.size()];
                if (stale(shot)) {
                    pick = &shot;
                    turn_ = (turn_ + i + 1) % wanted_.size();
                }
            }
        }

        if (pick || playing) {
            looking_ = -1;
        } else {
            for (auto& shot : wanted_) {
                if (looking_ >= 0 ? shot.slot == looking_ : isDue(shot)) {
                    pick = &shot;
                    looking_ = shot.slot;
                    break;
                }
            }
        }

        if (!pick) {
            looking_ = -1;
            pick = active ? active : &wanted_.front();   // all up to date: keep the active view alive
        }

        if (pick->slot != current_.slot || pick->ghost) {
            if (pick->slot != current_.slot || pick->key != current_.key) {
                settle_ = settleFrames;
            }
        }

        current_ = *pick;
        inFlight_ = true;
        return &current_;
    }

    int ViewScheduler::finished() {
        if (!inFlight_) {
            return -1;
        }

        inFlight_ = false;
        if (settle_ > 0) {
            --settle_;
            return -1;
        }

        isWaiting_ = false;
        Taken& taken = have_[current_.slot];
        const bool same = taken.key == current_.key;
        taken = {current_.key, same ? taken.again + (looking_ == current_.slot) : 0, 0, false};
        looking_ = -1;

        return current_.slot;
    }

    std::vector<int> ViewScheduler::unused() {
        std::vector<int> out;
        for (auto it = have_.begin(); it != have_.end();) {
            bool used = std::any_of(
                wanted_.begin(),
                wanted_.end(),
                [&](const Shot& shot) {
                    return shot.slot == it->first;
                }
            );

            if (used) {
                ++it;
                continue;
            }

            out.push_back(it->first);
            it = have_.erase(it);
        }

        return out;
    }
}   // namespace bb
