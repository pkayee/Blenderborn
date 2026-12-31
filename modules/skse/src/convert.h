// Between Blenderborn's math and the engine's. NiMatrix3 is row-major and multiplies column vectors.
#pragma once
#include "pch.h"

#include "blenderborn/core/math.h"

namespace bb {
    inline Vec3 fromNi(const RE::NiPoint3& point) {
        return {point.x, point.y, point.z};
    }

    inline RE::NiPoint3 toNi(Vec3 value) {
        return {value.x, value.y, value.z};
    }

    // Quaternion of the rotation whose columns are x, y and z.
    inline Quat fromAxes(Vec3 x, Vec3 y, Vec3 z) {
        float t = x.x + y.y + z.z;
        if (t > 0) {
            float s = std::sqrt(t + 1) * 2;
            return normalize(Quat{s / 4, (y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s});
        }

        if (x.x > y.y && x.x > z.z) {
            float s = std::sqrt(1 + x.x - y.y - z.z) * 2;
            return normalize(Quat{(y.z - z.y) / s, s / 4, (y.x + x.y) / s, (z.x + x.z) / s});
        }

        if (y.y > z.z) {
            float s = std::sqrt(1 + y.y - x.x - z.z) * 2;
            return normalize(Quat{(z.x - x.z) / s, (y.x + x.y) / s, s / 4, (z.y + y.z) / s});
        }

        float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
        return normalize(Quat{(x.y - y.x) / s, (z.x + x.z) / s, (z.y + y.z) / s, s / 4});
    }

    inline Vec3 column(const RE::NiMatrix3& matrix, int index) {
        return {matrix.entry[0][index], matrix.entry[1][index], matrix.entry[2][index]};
    }

    inline Transform fromNi(const RE::NiTransform& transform) {
        return {fromNi(transform.translate),
                fromAxes(
                    column(transform.rotate, 0),
                    column(transform.rotate, 1),
                    column(
                        transform.rotate,
                        2
                    )
                ),
                {transform.scale, transform.scale, transform.scale}};
    }

    inline void toNi(const Transform& transform, RE::NiTransform& out) {
        for (int c = 0; c < 3; ++c) {
            Vec3 axis;
            axis[c] = 1;

            Vec3 v = rotate(transform.rotation, axis);
            for (int r = 0; r < 3; ++r) {
                out.rotate.entry[r][c] = v[r];
            }
        }

        out.translate = toNi(transform.translation);
        out.scale = transform.scale.x;   // the engine scales uniformly
    }
}   // namespace bb
