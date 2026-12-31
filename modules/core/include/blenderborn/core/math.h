// Math used everywhere: vectors, quaternions, bone transforms and camera matrices.
// Convention: Skyrim space. +X right, +Y forward, +Z up, about 128 units per adult height.
#pragma once
#include <algorithm>
#include <cmath>

namespace bb {
    constexpr float kPi = 3.14159265358979f;
    inline float rad(float degrees) {
        return degrees * kPi / 180.f;
    }

    inline float deg(float radians) {
        return radians * 180.f / kPi;
    }

    inline float lerp(float a, float b, float amount) {
        return a + (b - a) * amount;
    }

    inline float clamp01(float value) {
        return std::clamp(value, 0.f, 1.f);
    }

    struct Vec3 {
        float x = 0, y = 0, z = 0;
        float& operator[](int i) {
            return (&x)[i];
        }

        float operator[](int i) const {
            return (&x)[i];
        }

        Vec3 operator+(Vec3 other) const {
            return {x + other.x, y + other.y, z + other.z};
        }

        Vec3 operator-(Vec3 other) const {
            return {x - other.x, y - other.y, z - other.z};
        }

        Vec3 operator*(float factor) const {
            return {x* factor, y* factor, z* factor};
        }

        Vec3 operator*(Vec3 other) const {
            return {x* other.x, y* other.y, z* other.z};
        }

        Vec3 operator-() const {
            return {-x, -y, -z};
        }

        Vec3& operator+=(Vec3 other) {
            return *this = *this + other;
        }
    };
    inline float dot(Vec3 a, Vec3 b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    inline Vec3 cross(Vec3 a, Vec3 b) {
        return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    }

    inline float length(Vec3 value) {
        return std::sqrt(dot(value, value));
    }

    inline Vec3 normalize(Vec3 value) {
        float l = length(value);
        return l > 1e-8f ? value * (1 / l) : Vec3{0, 0, 1};
    }

    inline Vec3 mix(Vec3 a, Vec3 b, float amount) {
        return a + (b - a) * amount;
    }

    struct Quat {
        float w = 1, x = 0, y = 0, z = 0;
        Quat operator*(Quat other) const {
            return {w* other.w - x* other.x - y* other.y - z* other.z,
                             w* other.x + x* other.w + y* other.z - z* other.y,
                             w* other.y - x* other.z + y* other.w + z* other.x,
                             w* other.z + x* other.y - y* other.x + z* other.w};
        }

        Quat conjugate() const {
            return {w, -x, -y, -z};
        }

        Quat operator-() const {
            return {-w, -x, -y, -z};
        }
    };
    inline float dot(Quat a, Quat b) {
        return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    }

    inline Quat normalize(Quat rotation) {
        float l = std::sqrt(dot(rotation, rotation));
        return l > 1e-8f ? Quat{rotation.w / l, rotation.x / l, rotation.y / l, rotation.z / l} : Quat{};
    }

    inline Vec3 rotate(Quat rotation, Vec3 value) {
        Vec3 u{rotation.x, rotation.y, rotation.z}, t = cross(u, value) * 2.f;
        return value + t * rotation.w + cross(u, t);
    }

    inline Quat axisAngle(Vec3 axis, float radians) {
        axis = normalize(axis);
        float s = std::sin(radians / 2);
        return {std::cos(radians / 2), axis.x * s, axis.y * s, axis.z * s};
    }

    // Shortest rotation taking direction a onto direction b.
    inline Quat fromTo(Vec3 a, Vec3 b) {
        a = normalize(a);
        b = normalize(b);

        float cosine = dot(a, b);
        if (cosine < -0.99999f) {
            return axisAngle(
                std::fabs(a.x) < .9f ? cross(a, {1, 0, 0}) : cross(
                    a,
                    {0, 1, 0}
                ),
                kPi
            );
        }

        Vec3 c = cross(a, b);
        return normalize(Quat{1 + cosine, c.x, c.y, c.z});
    }

    inline Quat slerp(Quat a, Quat b, float amount) {
        float cosine = dot(a, b);
        if (cosine < 0) {
            b = -b;
            cosine = -cosine;
        }

        if (cosine > .9995f) {
            return normalize(
                Quat{lerp(a.w, b.w, amount), lerp(a.x, b.x, amount), lerp(a.y, b.y, amount), lerp(
                    a.z,
                    b.z,
                    amount
                     )}
            );
        }

        float th = std::acos(cosine), s = std::sin(th), p = std::sin((1 - amount) * th) / s,
              q = std::sin(amount * th) / s;
        return {a.w * p + b.w * q, a.x * p + b.x * q, a.y * p + b.y * q, a.z * p + b.z * q};
    }

    // XYZ Euler in radians: rotate about X first, then Y, then Z (Blender's "XYZ" order).
    inline Quat fromEuler(Vec3 degrees) {
        return axisAngle({0, 0, 1}, degrees.z) * axisAngle({0, 1, 0}, degrees.y) * axisAngle({1, 0, 0}, degrees.x);
    }

    inline Vec3 toEuler(Quat rotation) {
        float sp = std::clamp(2 * (rotation.w * rotation.y - rotation.z * rotation.x), -1.f, 1.f);
        return {std::atan2(
            2 * (rotation.w * rotation.x + rotation.y * rotation.z),
            1 - 2 * (rotation.x * rotation.x + rotation.y * rotation.y)
                ), std::asin(sp),
                std::atan2(
                    2 * (rotation.w * rotation.z + rotation.x * rotation.y),
                    1 - 2 * (rotation.y * rotation.y + rotation.z * rotation.z)
                )};
    }

    // Angle in radians between two orientations.
    inline float angleBetween(Quat a, Quat b) {
        Quat d = a.conjugate() * b;
        return 2 * std::atan2(std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z), std::fabs(d.w));
    }

    // Translation, rotation, scale. The same decomposition Havok's hkQsTransform uses.
    struct Transform {
        Vec3 translation;
        Quat rotation;
        Vec3 scale{1, 1, 1};
        Vec3 apply(Vec3 point) const {
            return translation + rotate(rotation, scale * point);
        }

        Transform operator*(const Transform& transform) const {
            return {apply(transform.translation), normalize(rotation * transform.rotation), scale* transform.scale};
        }

        Transform inverse() const {
            Vec3 is{1 / scale.x, 1 / scale.y, 1 / scale.z};
            Quat ir = rotation.conjugate();
            return {is* rotate(ir, -translation), ir, is};
        }
    };
}   // namespace bb
