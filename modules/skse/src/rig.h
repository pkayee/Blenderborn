// Poses the live 3D of one actor. E says how to reach the engine's nodes (see game_host.cpp), so the tests can
// run this on nodes of their own.
//
// Only bones are posed. Hair, cloth and other parts that a physics mod moves hang between them, and those
// mods write a node's world position directly. While time stands still they even write the same one every
// frame, which would leave a skirt behind when the body is posed or placed elsewhere. So when time stops, each
// of those nodes is given the place it has at that moment relative to its parent: it keeps its folds and
// follows the body.
#pragma once
#include <utility>
#include <vector>

#include "blenderborn/core/skeleton.h"

namespace bb {
    template <class E>
    class Rig {
    public:
        using Node = typename E::Node;
        Skeleton skeleton;
        Node* root = nullptr;   // the 3D the nodes belong to

        ~Rig() {
            letGo();
        }

        Rig() = default;
        Rig(Rig&&) = default;
        Rig& operator=(Rig&& other) {
            letGo();
            skeleton = std::move(other.skeleton);
            root = std::exchange(other.root, nullptr);
            keep_ = std::move(other.keep_);

            bones_ = std::move(other.bones_);
            before_ = std::move(other.before_);
            loose_ = std::move(other.loose_);

            touched_ = std::move(other.touched_);
            return *this;
        }

        void bind(Node* node) {
            letGo();
            root = node;
            keep_ = typename E::Strong(node);   // the game may throw it away while we still know its bones
            bones_.assign(skeleton.bones.size(), nullptr);
            before_.assign(bones_.size(), {});

            touched_.assign(
                bones_.size(),
                false
            );

            for (size_t i = 1; i < bones_.size(); ++i) {
                Node* found = E::find(root, skeleton.bones[i].name);

                // A second node of the same name can sit in another branch, on a weapon for example. Such a bone is
                // left alone: measuring it from the wrong parent would throw it across the map.
                if (found && found != root && reaches(found, above(int(i)))) {
                    bones_[i] = found;
                    before_[i] = E::local(found);
                }
            }
        }

        // Call when time stops, before posing.
        void catchLoose() {
            letGo();
            walk(root);
        }

        // Call when time runs again, and when done: gives those nodes back as they were.
        void letGo() {
            for (auto& l : loose_) {
                E::setLocal(E::get(l.first), l.second);
            }
            loose_.clear();
        }

        // Undoes all of it. The game animates most bones again by itself, but not the extra ones skeleton mods add.
        void restore() {
            for (size_t i = 1; i < bones_.size(); ++i) {
                if (bones_[i] && !untouched(i)) {
                    E::setLocal(bones_[i], before_[i]);
                }
            }

            letGo();
            E::refresh(root);
        }

        size_t looseCount() const {
            return loose_.size();
        }

        void pose(const Pose& pose, const Transform& placed) {
            Node* up = E::parent(root);
            E::setLocal(root, up ? E::world(up).inverse() * placed : placed);

            for (size_t i = 1; i < bones_.size(); ++i) {
                if (!bones_[i]) {
                    continue;
                }

                if (skeleton.bones[i].extra) {
                    // Tails, ears and whatever mods add belong to physics and the game, until someone poses them.
                    const Transform& transform = skeleton.bones[i].rest;
                    const bool still = length(pose[i].translation - transform.translation) < 1e-3f && angleBetween(
                        pose[i].rotation,
                        transform.rotation
                        ) < 1e-3f && length(pose[i].scale - transform.scale) < 1e-3f;

                    if (still && touched_[i]) {
                        E::setLocal(bones_[i], before_[i]);
                    }
                    if (!still && !touched_[i]) {
                        before_[i] = E::local(bones_[i]);
                    }

                    touched_[i] = !still;
                    if (still) {
                        continue;
                    }
                }

                Transform want = pose[i];
                for (int q = skeleton.bones[i].parent; q > 0 && !bones_[size_t(q)];
                     q = skeleton.bones[size_t(q)].parent) {
                    want = pose[size_t(q)] * want;
                }

                E::setLocal(bones_[i], between(bones_[i], above(int(i))).inverse() * want);
            }

            E::refresh(root);
        }

        // The pose the actor has now, for recording.
        Pose read(const Transform& placed) const {
            Pose pose = skeleton.restPose();
            pose[0] = placed;
            for (size_t i = 1; i < bones_.size(); ++i) {
                int q = skeleton.bones[i].parent;
                if (bones_[i] && !untouched(i) && (q <= 0 || bones_[size_t(q)])) {
                    pose[i] = between(bones_[i], above(int(i))) * E::local(bones_[i]);
                }
            }

            return pose;
        }

    private:
        bool untouched(size_t i) const {
            return skeleton.bones[i].extra && !touched_[i];
        }

        // The nearest bone above this one that is present, or the root.
        Node* above(int i) const {
            for (int q = skeleton.bones[size_t(i)].parent; q > 0; q = skeleton.bones[size_t(q)].parent) {
                if (bones_[size_t(q)]) {
                    return bones_[size_t(q)];
                }
            }

            return root;
        }

        static bool reaches(Node* node, Node* top) {
            while (node && node != top) {
                node = E::parent(node);
            }
            return node;
        }

        // Everything other mods put between two bones, from below `top` down to the parent of n.
        static Transform between(Node* node, Node* top) {
            Transform transform;
            for (Node* above = E::parent(node); above && above != top; above = E::parent(above)) {
                transform = E::local(above) * transform;
            }
            return transform;
        }

        void walk(Node* node) {
            E::children(
                node,
                [&](Node* child) {
                    const Transform now = E::world(node).inverse() * E::world(child), own = E::local(child);
                    bool bone = false;
                    for (size_t i = 0; i < bones_.size(); ++i) {
                        bone |= bones_[i] == child && !untouched(i);
                    }

                    // World positions have about two decimals this far from the map's center.
                    if (!bone && (length(now.translation - own.translation) > .1f || angleBetween(
                        now.rotation,
                        own.rotation
                                  ) > .01f)) {
                        loose_.push_back({E::keep(child), own});
                        E::setLocal(child, now);
                    }

                    walk(child);
                }
            );
        }

        typename E::Strong keep_{};
        std::vector<Node*> bones_;   // one per bone, null when missing
        std::vector<Transform> before_;   // the local transform each had when bound, or when first posed for extra ones
        std::vector<bool> touched_;   // extra bones someone has posed
        std::vector<std::pair<typename E::Strong, Transform>> loose_;   // with the local transform it had
    };
}   // namespace bb
