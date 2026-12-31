// Importers for outside formats. Animation importers all produce a SampledClip (one pose per frame on the
// source's own skeleton), and applyClip turns that into editable keys on the project's skeleton.
#pragma once
#include <string>
#include <vector>

#include "blenderborn/core/document.h"

namespace bb {
    struct SampledClip {
        std::string name;
        float fps = 30;
        Skeleton skeleton;
        std::vector<Pose> frames;
        std::vector<Marker> events;
    };
    // Replaces the document's bone animation, events, length and frame rate. Shapes and VFX are kept.
    // Key reduction leaves only the keys that matter, so a baked clip is editable by hand.
    // Returns how many bones the two rigs have in common. With none, the document is left alone.
    int applyClip(const SampledClip& clip, Document& document, bool reduceKeys = true);
    SampledClip sampleDocument(const Document& document, const Skeleton& target);

    // Wavefront OBJ geometry: v and f records with any polygon size and negative indices. Materials and UVs
    // are ignored. `yUp` converts from the OBJ default to Skyrim's Z-up.
    bool importObj(const std::string& text, MeshData& out, std::string& error, bool yUp = true);

    // JSON written by tools/blender/export_blenderborn.py from a .blend action.
    bool importBlenderJson(const std::string& text, SampledClip& out, std::string& error);

    // Binary or ASCII FBX, through ufbx. Reads the first animation stack, or the one named.
    bool importFbx(const std::string& bytes, SampledClip& out, std::string& error, const std::string& stack = "");
}   // namespace bb
