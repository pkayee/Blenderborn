#include "blenderborn/io/import.h"

#include <cstdlib>
#include <cstring>
#include <set>

#include "blenderborn/io/json.h"
#include "ufbx.h"

namespace bb {
    int applyClip(const SampledClip& clip, Document& document, bool reduceKeys) {
        std::set<std::string> have;
        for (auto& bone : clip.skeleton.bones) {
            have.insert(canonicalBoneName(bone.name));
        }

        int common = 0;
        for (auto& bone : document.skeleton.bones) {
            common += int(have.count(canonicalBoneName(bone.name)));
        }
        if (!common) {
            return 0;
        }

        // Faces and the actor's place on stage are not part of a clip, so they stay.
        std::erase_if(
            document.tracks,
            [&](const Track& track) {
                return !track.isShape && track.target != kPlaceBone && document.skeleton.find(track.target) >= 0;
            }
        );

        std::erase_if(document.markers, [](const Marker& marker) { return marker.kind == MarkerKind::Event; });
        document.markers.insert(document.markers.end(), clip.events.begin(), clip.events.end());
        document.sortMarkers();

        if (!clip.name.empty()) {
            document.name = clip.name;
        }

        int last = std::max(0, int(clip.frames.size()) - 1);
        if (document.cast.size() < 2) {
            document.fps = clip.fps;
            document.start = 0;
            document.end = last;
        } else {
            document.end = std::max(document.end, last);   // other actors are already timed: only make room
        }

        size_t boneCount = document.skeleton.bones.size();
        std::vector<Pose> poses;
        for (auto& f : clip.frames) {
            poses.push_back(retarget(clip.skeleton, f, document.skeleton));
        }

        // Built in bulk: inserting keys one at a time would re-sort for every key.
        for (size_t bone = 0; bone < boneCount; ++bone) {
            const Transform& rest = document.skeleton.bones[bone].rest;
            bool moved = false, rotation = false, scaled = false;
            for (auto& p : poses) {
                moved |= length(p[bone].translation - rest.translation) > 1e-3f;
                rotation |= angleBetween(p[bone].rotation, rest.rotation) > 1e-4f;
                scaled |= length(p[bone].scale - rest.scale) > 1e-4f;
            }

            if ((!moved && !rotation && !scaled) || document.skeleton.bones[bone].name == kPlaceBone) {
                continue;
            }

            Track track;
            track.target = document.skeleton.bones[bone].name;

            Quat previous = rest.rotation;
            for (size_t frame = 0; frame < poses.size(); ++frame) {
                Transform transform = poses[frame][bone];
                if (dot(previous, transform.rotation) < 0) {
                    transform.rotation = -transform.rotation;
                }

                previous = transform.rotation;
                const float numbers[10] = {transform.translation.x, transform.translation.y, transform.translation.z,
                                           transform.rotation.w, transform.rotation.x, transform.rotation.y,
                                           transform.rotation.z, transform.scale.x, transform.scale.y,
                                           transform.scale.z};

                for (int c = 0; c < ChannelCount; ++c) {
                    if (c <= LocZ ? moved : c <= RotZ ? rotation
                        : scaled) {
                        track.curves[c].keys.push_back({float(frame), numbers[c], Interpolation::Linear});
                    }
                }
            }

            for (auto& c : track.curves) {
                c.updateHandles();
            }

            document.tracks.push_back(std::move(track));
        }

        if (reduceKeys) {
            document.simplify();
        }

        return common;
    }

    SampledClip sampleDocument(const Document& document, const Skeleton& target) {
        SampledClip clip;
        clip.name = document.name;
        clip.fps = document.fps;
        clip.skeleton = target;

        for (int f = document.start; f <= document.end; ++f) {
            clip.frames.push_back(retarget(document.skeleton, document.evaluatePose(float(f)), target));
        }

        for (auto& marker : document.markers) {
            if (marker.kind == MarkerKind::Event && marker.frame >= document.start && marker.frame <= document.end) {
                clip.events.push_back({marker.frame - document.start, marker.text, marker.kind});
            }
        }

        return clip;
    }

    bool importObj(const std::string& text, MeshData& out, std::string& error, bool yUp) {
        MeshData mesh;
        const char* at = text.c_str(), * end = at + text.size();

        for (int line = 1; at < end; ++line) {
            const char* e = static_cast<const char*>(std::memchr(at, '\n', size_t(end - at)));
            if (!e) {
                e = end;
            }

            std::string l(at, e);
            at = e + 1;

            const char* cursor = l.c_str();
            while (*cursor == ' ' || *cursor == '\t') {
                ++cursor;
            }

            char* next;
            if (cursor[0] == 'v' && (cursor[1] == ' ' || cursor[1] == '\t')) {
                float x = std::strtof(cursor + 1, &next), y = std::strtof(next, &next), z = std::strtof(next, &next);
                mesh.positions.push_back(yUp ? Vec3{x, -z, y} : Vec3{x, y, z});
            } else if (cursor[0] == 'f' && (cursor[1] == ' ' || cursor[1] == '\t')) {
                std::vector<uint32_t> poly;
                const char* number = cursor + 1;

                for (;;) {
                    long index = std::strtol(number, &next, 10);
                    if (next == number) {
                        break;
                    }

                    long n = long(mesh.positions.size());
                    if (index < 0) {
                        index += n + 1;
                    }

                    if (index < 1 || index > n) {
                        error = "Line " + std::to_string(line) + " refers to a vertex that does not exist.";
                        return false;
                    }

                    poly.push_back(uint32_t(index - 1));
                    number = next;
                    while (*number && *number != ' ' && *number != '\t') {
                        ++number;   // skip /uv/normal
                    }
                }

                for (size_t i = 2; i < poly.size(); ++i) {
                    mesh.indices.insert(mesh.indices.end(), {poly[0], poly[i - 1], poly[i]});
                }
            }
        }

        if (mesh.indices.empty()) {
            error = "No faces found in this OBJ file.";
            return false;
        }

        out = std::move(mesh);
        return true;
    }

    static bool finishSkeleton(const Skeleton& skeleton, std::string& error) {
        if (skeleton.bones.empty()) {
            error = "No bones found.";
            return false;
        }

        for (size_t i = 0; i < skeleton.bones.size(); ++i) {
            if (skeleton.bones[i].parent >= int(i)) {
                error = "Bone \"" + skeleton.bones[i].name + "\" is listed before its parent.";
                return false;
            }
        }

        return true;
    }

    bool importBlenderJson(const std::string& text, SampledClip& out, std::string& error) {
        Json json;
        if (!Json::parse(text, json, error)) {
            return false;
        }

        if (json["format"].asText() != "blenderborn-interchange") {
            error = "This JSON was not written by export_blenderborn.py.";
            return false;
        }

        auto transformFrom = [](const Json& item) {
            return Transform{{item.at(0).asFloat(), item.at(1).asFloat(), item.at(2).asFloat()},
                normalize(
                    Quat{item.at(3).asFloat(1), item.at(4).asFloat(), item.at(5).asFloat(),
                         item.at(6).asFloat()}
                ),
                {item.at(7).asFloat(1), item.at(8).asFloat(1), item.at(9).asFloat(1)}};
        };

        SampledClip clip;
        clip.name = json["name"].asText();
        clip.fps = std::clamp(json["fps"].asFloat(30), 1.f, 240.f);

        for (auto& item : json["bones"].items()) {
            clip.skeleton.bones.push_back(
                {item["name"].asText(), item["parent"].asInteger(-1),
                 transformFrom(item["rest"])}
            );
        }

        if (!finishSkeleton(clip.skeleton, error)) {
            return false;
        }

        for (auto& item : json["frames"].items()) {
            if (item.items().size() != clip.skeleton.bones.size()) {
                error = "A frame does not have one transform per bone.";
                return false;
            }

            Pose pose;
            for (auto& event : item.items()) {
                pose.push_back(transformFrom(event));
            }

            clip.frames.push_back(std::move(pose));
        }

        for (auto& item : json["markers"].items()) {
            clip.events.push_back({item["frame"].asFloat(), item["text"].asText(), MarkerKind::Event});
        }

        if (clip.frames.empty()) {
            error = "The action has no frames.";
            return false;
        }

        out = std::move(clip);
        return true;
    }

    bool importFbx(const std::string& bytes, SampledClip& out, std::string& reason, const std::string& stack) {
        ufbx_load_opts loadOptions{};
        loadOptions.target_axes = ufbx_axes_right_handed_z_up;
        loadOptions.target_unit_meters = 0;   // retargeting scales by rig height, so units do not matter
        loadOptions.space_conversion = UFBX_SPACE_CONVERSION_ADJUST_TRANSFORMS;
        ufbx_error error;

        ufbx_scene* scene = ufbx_load_memory(bytes.data(), bytes.size(), &loadOptions, &error);
        if (!scene) {
            reason = "Could not read the FBX file: " + std::string(
                error.description.data,
                error.description.length
            );
            return false;
        }

        struct Free {
            ufbx_scene* scene;
            ~Free() {
                ufbx_free_scene(scene);
            }
        } guard{scene};

        const ufbx_anim_stack* animStack = nullptr;
        for (size_t i = 0; i < scene->anim_stacks.count; ++i) {
            if (!animStack || scene->anim_stacks.data[i]->name.data == stack) {
                animStack = scene->anim_stacks.data[i];
            }
        }

        if (!animStack) {
            reason = "The FBX file has no animation.";
            return false;
        }

        auto transformFrom = [](const ufbx_transform& transform) {
            return Transform{{float(transform.translation.x), float(transform.translation.y),
                float(transform.translation.z)},
                normalize(
                    Quat{float(transform.rotation.w), float(transform.rotation.x),
                         float(transform.rotation.y),
                         float(transform.rotation.z)}
                ),
                {float(transform.scale.x), float(transform.scale.y), float(transform.scale.z)}};
        };

        SampledClip clip;
        clip.name = animStack->name.data;
        clip.fps = scene->settings.frames_per_second > 0 ? std::clamp(
            float(scene->settings.frames_per_second),
            1.f,
            120.f
            ) : 30;

        // Take bones and their ancestors, so an armature object's own transform is not lost. ufbx sorts nodes
        // by depth, which puts parents first.
        std::vector<bool> used(scene->nodes.count);
        bool any = false;

        for (size_t i = 0; i < scene->nodes.count; ++i) {
            if (scene->nodes.data[i]->bone) {
                for (ufbx_node* node = scene->nodes.data[i]; node; node = node->parent) {
                    used[node->typed_id] = true;
                    any = true;
                }
            }
        }

        if (!any) {
            reason = "The FBX file has animation but no bones.";
            return false;
        }

        std::vector<ufbx_node*> nodes;
        std::vector<int> slot(scene->nodes.count, -1);

        for (size_t i = 0; i < scene->nodes.count; ++i) {
            ufbx_node* node = scene->nodes.data[i];
            if (!used[node->typed_id]) {
                continue;
            }

            slot[node->typed_id] = int(nodes.size());
            clip.skeleton.bones.push_back(
                {node->name.data, node->parent ? slot[node->parent->typed_id] : -1,
                 transformFrom(node->local_transform)}
            );

            nodes.push_back(node);
        }

        if (!finishSkeleton(clip.skeleton, reason)) {
            return false;
        }

        double length = std::max(0.0, animStack->time_end - animStack->time_begin);
        int frames = int(std::min(length * clip.fps + .5, 100000.0)) + 1;

        for (int frame = 0; frame < frames; ++frame) {
            Pose pose;
            for (auto* node : nodes) {
                pose.push_back(
                    transformFrom(
                        ufbx_evaluate_transform(
                            animStack->anim,
                            node,
                            animStack->time_begin + frame / double(clip.fps)
                        )
                    )
                );
            }

            clip.frames.push_back(std::move(pose));
        }

        out = std::move(clip);
        return true;
    }
}   // namespace bb
