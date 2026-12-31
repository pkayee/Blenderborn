// Turning a head as one thing. The neck takes its share, as real necks do, and the bones are keyed as always, so
// exported animations have it too.
#pragma once
#include "skeleton.h"

namespace bb {
    int headBone(const Skeleton& skeleton);   // -1 if it has none
    struct HeadTurn {
        float nod = 0, turn = 0, tilt = 0;
    };   // degrees from straight ahead: up, to its right, to its right shoulder
    bool headTurn(const Skeleton& skeleton, const Pose& pose, HeadTurn& out);
    bool turnHead(const Skeleton& skeleton, Pose& pose, HeadTurn to);   // changes the neck and the head
    bool headTurnTo(const Skeleton& skeleton, const Pose& pose, Vec3 point, HeadTurn& out);   // to face a point, as far as a neck goes
}   // namespace bb
