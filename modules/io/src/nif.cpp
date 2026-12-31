#include "blenderborn/io/nif.h"

#include <cstdio>
#include <cstring>

namespace bb {
    MeshData shapeGeometry(const Shape& shape, bool applyScale) {
        MeshData mesh;
        auto triangle = [&](Vec3 a, Vec3 b, Vec3 c) {
            for (Vec3 v : {a, b, c}) {
                mesh.indices.push_back(uint32_t(mesh.positions.size()));
                mesh.positions.push_back(v);
            }
        };

        if (shape.kind == ShapeKind::Box || shape.kind == ShapeKind::Plane) {
            for (int axis = 0; axis < 3; ++axis) {
                for (float side : {-.5f, .5f}) {
                    if (shape.kind == ShapeKind::Plane && axis != 2) {
                        continue;   // both faces, so it shows from below too
                    }

                    Vec3 normal, across, upward;
                    normal[axis] = shape.kind == ShapeKind::Plane ? 0 : side;
                    across[(axis + 1) % 3] = .5f;

                    upward[(axis + 2) % 3] = side > 0 ? .5f : -.5f;
                    triangle(normal - across - upward, normal + across - upward, normal + across + upward);
                    triangle(normal - across - upward, normal + across + upward, normal - across + upward);
                }
            }
        } else if (shape.kind == ShapeKind::Cylinder || shape.kind == ShapeKind::Rope) {
            for (int i = 0; i < 32; ++i) {
                float a = 2 * kPi * float(i) / 32, b = 2 * kPi * float(i + 1) / 32;
                Vec3 p{std::cos(a) * .5f, std::sin(a) * .5f, 0}, q{std::cos(b) * .5f, std::sin(b) * .5f, 0},
                z{0, 0, .5f};

                triangle(p - z, q - z, q + z);
                triangle(p - z, q + z, p + z);
                triangle(z, p + z, q + z);
                triangle(-z, q - z, p - z);
            }
        } else if (shape.kind == ShapeKind::Sphere) {
            auto at = [](int i, int j) {
                float a = kPi * float(i) / 16, b = 2 * kPi * float(j) / 32;
                return Vec3{std::sin(a) * std::cos(b), std::sin(a) * std::sin(b), std::cos(a)} *.5f;
            };

            for (int i = 0; i < 16; ++i) {
                for (int j = 0; j < 32; ++j) {
                    if (i < 15) {
                        triangle(at(i, j), at(i + 1, j), at(i + 1, j + 1));
                    }
                    if (i > 0) {
                        triangle(at(i, j), at(i + 1, j + 1), at(i, j + 1));
                    }
                }
            }
        } else if (shape.mesh) {
            mesh = *shape.mesh;
        }

        const Vec3 size = shape.kind == ShapeKind::Rope ? Vec3{shape.base.scale.x, shape.base.scale.x,
                                                               ropePart(shape)} : shape.base.scale;
        if (applyScale) {
            for (auto& p : mesh.positions) {
                p = p * size;
            }
        }

        return mesh;
    }

    namespace {
        struct Out {
            std::string b;
            template <class T>
            Out& put(T v) {
                b.append(reinterpret_cast<const char*>(&v), sizeof v);
                return *this;
            }

            Out& u32(uint32_t v) {
                return put(v);
            }

            Out& i32(int32_t int32T) {
                return put(int32T);
            }

            Out& number(float v) {
                return put(v);
            }

            Out& vector(Vec3 v) {
                return number(v.x).number(v.y).number(v.z);
            }

            Out& text(const std::string& s) {
                u32(uint32_t(s.size()));
                b += s;
                return *this;
            }
        };
        uint8_t unit(float v) {
            return uint8_t(
                std::lround(
                    (std::clamp(
                        v,
                        -1.f,
                        1.f
                     ) * .5f + .5f) * 255
                )
            );
        }

        // NiObjectNET and NiAVObject, shared by the node and the shape
        void sceneObject(Out& out, uint32_t name) {
            out.u32(name).u32(0).i32(-1);   // name, no extra data, no controller
            out.u32(14).vector({}).vector({1, 0, 0}).vector({0, 1, 0}).vector({0, 0, 1}).number(1).i32(-1);   // flags, transform, no collision
        }
    }   // namespace

    bool writeNif(
        const Shape& shape,
        std::string& out,
        std::string& error
    ) {
        MeshData mesh = shapeGeometry(shape);
        if (mesh.indices.empty()) {
            error = "This shape has no geometry.";
            return false;
        }

        // Flat for shapes and OBJ alike, except the round ones.
        struct Vertex {
            Vec3 position, normal;
        };

        std::vector<Vertex> vertices;
        const bool tube = shape.kind == ShapeKind::Cylinder || shape.kind == ShapeKind::Rope,
                   round = tube || shape.kind == ShapeKind::Sphere;

        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            Vec3 p[3] = {mesh.positions[mesh.indices[i]], mesh.positions[mesh.indices[i + 1]],
                         mesh.positions[mesh.indices[i + 2]]};
            Vec3 normal = normalize(cross(p[1] - p[0], p[2] - p[0])),
                 is{1 / shape.base.scale.x, 1 / shape.base.scale.y, 1 / shape.base.scale.z};

            for (Vec3 corner : p) {
                Vec3 cornerNormal = normal;
                if (round && shape.kind == ShapeKind::Sphere) {
                    cornerNormal = normalize(corner * is * is);
                }

                if (tube && std::fabs(normal.z) < .5f) {
                    cornerNormal = normalize(
                        shape.kind == ShapeKind::Rope ? Vec3{corner.x, corner.y, 0} : Vec3{corner.x,
                                                                                           corner.y, 0} *is * is
                    );
                }

                vertices.push_back({corner, cornerNormal});
            }
        }

        // A block holds at most 65535 vertices, so large OBJ files become several shapes under one node.
        constexpr size_t kMax = 65535 / 3 * 3;
        const size_t parts = (vertices.size() + kMax - 1) / kMax;
        std::vector<std::pair<uint16_t, std::string>> blocks;   // type index, bytes

        enum : uint16_t { Fade,
                          Tri,
                          Shader,
                          Textures };

        Out node;
        sceneObject(node, 0);
        node.u32(uint32_t(parts));

        for (size_t k = 0; k < parts; ++k) {
            node.i32(int32_t(1 + k));
        }

        node.u32(0);
        blocks.emplace_back(Fade, node.b);

        const int32_t shader = int32_t(1 + parts);
        for (size_t k = 0; k < parts; ++k) {
            const size_t first = k * kMax, count = std::min(kMax, vertices.size() - first);
            Vec3 low = vertices[first].position, high = low;
            for (size_t i = first; i < first + count; ++i) {
                for (int c = 0; c < 3; ++c) {
                    low[c] = std::min(low[c], vertices[i].position[c]);
                    high[c] = std::max(high[c], vertices[i].position[c]);
                }
            }

            Vec3 middle = (low + high) * .5f;
            Out block;
            sceneObject(block, 1);
            block.vector(middle).number(length(high - middle)).i32(-1).i32(shader).i32(-1);   // bounds, no skin, shader, no alpha

            // Per vertex: position, bitangent X, UV as half floats, normal, tangent, color. 32 bytes.
            const uint64_t attributes = 0x1 | 0x2 | 0x8 | 0x10 | 0x20;
            block.put<uint64_t>(8ull | 4ull << 8 | 5ull << 16 | 6ull << 20 | 7ull << 24 | attributes << 44);
            block.put(uint16_t(count / 3)).put(uint16_t(count)).u32(uint32_t(count * 32 + count / 3 * 6));

            for (size_t i = first; i < first + count; ++i) {
                Vec3 tangent = normalize(
                    cross(
                        std::fabs(vertices[i].normal.z) < .9f ? Vec3{0, 0, 1} : Vec3{0, 1, 0},
                        vertices[i].normal
                    )
                    ),
                     bitangent = cross(
                    vertices[i].normal,
                    tangent
                     );

                block.vector(vertices[i].position).number(bitangent.x).put<uint16_t>(0).put<uint16_t>(0);
                for (float c : {vertices[i].normal.x, vertices[i].normal.y, vertices[i].normal.z, bitangent.y,
                                tangent.x,
                                tangent.y, tangent.z, bitangent.z}) {
                    block.put(unit(c));
                }

                for (float c : {shape.color.x, shape.color.y, shape.color.z}) {
                    block.put(uint8_t(clamp01(c) * 255));
                }

                block.put<uint8_t>(255);
            }

            for (size_t i = 0; i < count; ++i) {
                block.put(uint16_t(i));
            }

            block.u32(0);   // no particle data
            blocks.emplace_back(Tri, block.b);
        }

        Out block;
        block.u32(0).i32(-1).u32(0).i32(-1);
        block.u32(1u << 0 | 1u << 8 | 1u << 9 | 1u << 22 | 1u << 31);   // specular, receives and casts shadows, own emit, depth test
        block.u32(1u << 0 | 1u << 5);   // writes depth, vertex colors

        block.number(0).number(0).number(1).number(1).i32(
            shader
            + 1
        ).vector({}).number(1).u32(3).number(1).number(0).number(60).vector(
            {1, 1,
             1}
        ).number(.4f).number(.3f).number(
            2
        );

        blocks.emplace_back(Shader, block.b);
        Out writer;
        writer.u32(9).text("textures\\Blenderborn\\white.dds").text("textures\\Blenderborn\\flat_n.dds");

        for (int i = 0; i < 7; ++i) {
            writer.u32(0);
        }

        blocks.emplace_back(Textures, writer.b);

        Out file;
        file.b = "Gamebryo File Format, Version 20.2.0.7\n";
        file.u32(0x14020007).put<uint8_t>(1).u32(12).u32(uint32_t(blocks.size())).u32(100);

        for (const char* t : {"Blenderborn", "", ""}) {
            file.put(uint8_t(std::strlen(t) + 1));
            file.b.append(t, std::strlen(t) + 1);
        }

        file.put<uint16_t>(4);
        for (const char* t : {"BSFadeNode", "BSTriShape", "BSLightingShaderProperty", "BSShaderTextureSet"}) {
            file.text(t);
        }
        for (auto& b : blocks) {
            file.put(b.first);
        }
        for (auto& b : blocks) {
            file.u32(uint32_t(b.second.size()));
        }

        file.u32(2).u32(11).text("Blenderborn").text("Mesh").u32(0);
        for (auto& b : blocks) {
            file.b += b.second;
        }

        file.u32(1).i32(0);
        out = std::move(file.b);
        return true;
    }

    std::string nifName(const Shape& shape) {
        uint64_t hash = 1469598103934665603ull;   // FNV-1a
        auto add = [&](const void* user, size_t n) {
            for (size_t i = 0; i < n; ++i) {
                hash = (hash ^ static_cast<const uint8_t*>(user)[i]) * 1099511628211ull;
            }
        };

        int k = int(shape.kind);
        add(&k, sizeof k);
        add(&shape.base.scale, sizeof shape.base.scale);
        add(&shape.color, sizeof shape.color);

        if (shape.mesh) {
            add(shape.mesh->positions.data(), shape.mesh->positions.size() * sizeof(Vec3));
            add(
                shape.mesh->indices.data(),
                shape.mesh->indices.size() * 4
            );
        }

        char b[24];
        std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(hash));
        return b;
    }

    std::string solidDds(uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
        Out out;
        out.b = "DDS ";
        out.u32(124).u32(0x100F).u32(4).u32(4).u32(16).u32(0).u32(0);

        for (int i = 0; i < 11; ++i) {
            out.u32(0);
        }

        out.u32(32).u32(0x41).u32(0).u32(32).u32(0xFF0000).u32(0xFF00).u32(0xFF).u32(0xFF000000);   // 32-bit BGRA
        out.u32(0x1000).u32(0).u32(0).u32(0).u32(0);
        for (int i = 0; i < 16; ++i) {
            out.put(blue).put(green).put(red).put(alpha);
        }

        return out.b;
    }
}   // namespace bb
