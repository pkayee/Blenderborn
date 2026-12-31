#include "blenderborn/core/head.h"

#include <algorithm>
#include <cmath>

namespace bb {
    int headBone(const Skeleton& skeleton) {
        if (int h = skeleton.find("NPC Head [Head]"); h >= 0) {
            return h;
        }

        for (size_t b = 0; b < skeleton.bones.size(); ++b) {   // creatures name theirs differently
            if (auto& n = skeleton.bones[b].name;
                !skeleton.bones[b].extra && (n.find("Head") != n.npos || n.find("head") != n.npos)) {
                return int(b);
            }
        }

        return -1;
    }

    namespace {
        struct Neck {
            size_t head, neck, chest;
            Pose rest;
        };
        bool neckOf(const Skeleton& skeleton, Neck& neck) {
            const int h = headBone(skeleton), n = h < 0 ? -1 : skeleton.bones[size_t(h)].parent,
                      c = n < 0 ? -1 : skeleton.bones[size_t(n)].parent;
            if (c < 1) {
                return false;   // 0 is its place on stage
            }

            neck = {size_t(h), size_t(n), size_t(c), skeleton.restPose()};
            neck.rest[0] = {};   // so that forward is Y
            neck.rest = skeleton.toWorld(neck.rest);

            return true;
        }

        Quat quatOf(HeadTurn turn) {
            return axisAngle({0, 0, 1}, rad(-turn.turn)) * axisAngle({1, 0, 0}, rad(turn.nod)) * axisAngle(
                {0, 1, 0},
                rad(turn.tilt)
            );
        }
    }   // namespace

    bool headTurn(const Skeleton& skeleton, const Pose& pose, HeadTurn& out) {
        Neck neck;
        if (!neckOf(skeleton, neck) || pose.size() != skeleton.bones.size()) {
            return false;
        }

        const Pose wanted = skeleton.toWorld(pose);

        // How far the head is from where the chest alone would carry it, seen along the body's own axes.
        const Quat a = normalize(
            neck.rest[neck.chest].rotation * wanted[neck.chest].rotation.conjugate()
            * wanted[neck.head].rotation * neck.rest[neck.head].rotation.conjugate()
        );

        const Vec3 nose = rotate(a, {0, 1, 0});
        out.nod = deg(std::asin(std::clamp(nose.z, -1.f, 1.f)));
        out.turn = deg(std::atan2(nose.x, nose.y));
        const Quat left = quatOf({out.nod, out.turn, 0}).conjugate() * a;
        out.tilt = deg(std::remainder(2 * std::atan2(left.y, left.w), 2 * kPi));

        return true;
    }

    bool turnHead(const Skeleton& skeleton, Pose& pose, HeadTurn to) {
        Neck measured;
        if (!neckOf(skeleton, measured) || pose.size() != skeleton.bones.size()) {
            return false;
        }

        const Pose wanted = skeleton.toWorld(pose);
        const Quat all = quatOf(to),
                   chest = wanted[measured.chest].rotation * measured.rest[measured.chest].rotation.conjugate();
        const Quat neck = normalize(chest * slerp({}, all, .4f) * measured.rest[measured.neck].rotation),
                   head = normalize(chest * all * measured.rest[measured.head].rotation);
        pose[measured.neck].rotation = normalize(wanted[measured.chest].rotation.conjugate() * neck);
        pose[measured.head].rotation = normalize(neck.conjugate() * head);

        return true;
    }

    bool headTurnTo(const Skeleton& skeleton, const Pose& pose, Vec3 point, HeadTurn& out) {
        Neck neck;
        if (!neckOf(skeleton, neck) || pose.size() != skeleton.bones.size()) {
            return false;
        }

        const Pose wanted = skeleton.toWorld(pose);
        const Vec3 direction = rotate(
            neck.rest[neck.chest].rotation * wanted[neck.chest].rotation.conjugate(),
            point - wanted[neck.head].translation
        );

        if (length(direction) < 1) {
            return false;
        }

        out = {std::clamp(deg(std::atan2(direction.z, std::hypot(direction.x, direction.y))), -50.f, 50.f),
               std::clamp(
                   deg(std::atan2(direction.x, direction.y)),
                   -80.f,
                   80.f
               ), 0};

        return true;
    }
}   // namespace bb
