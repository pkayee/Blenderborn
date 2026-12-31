// Writes meshes the game can load, so shapes and imported OBJ files are drawn by Skyrim itself, with its
// lighting, shadows and whatever shaders you run. Skyrim SE format (20.2.0.7, stream 100).
#pragma once
#include <string>

#include "blenderborn/core/document.h"

namespace bb {
    // Triangles of a shape in its own space, before base.t and base.r but with base.s applied: the engine
    // supports only uniform scale on a node, so stretching is baked into the mesh.
    MeshData shapeGeometry(const Shape& shape, bool applyScale = true);
    bool writeNif(const Shape& shape, std::string& out, std::string& error);
    // A stable name for that mesh. Same looks, same name, so files are written once.
    std::string nifName(const Shape& shape);
    std::string solidDds(uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha);   // 4x4 texture
}   // namespace bb
