#include "blenderborn/core/document.h"

#include <set>

namespace bb {
    const char* const kChannelNames[ChannelCount] = {"X Location", "Y Location", "Z Location", "W Rotation",
                                                     "X Rotation",
                                                     "Y Rotation", "Z Rotation", "X Scale", "Y Scale", "Z Scale"};
    const char* const kVfxNames[] = {"Fire", "Frost", "Shock", "Healing", "Ward", "Weapon trail", "Shout"};
    static constexpr float kTolerance = 1e-3f;

    // ---- FCurve ---------------------------------------------------------------------------------------
    int FCurve::find(float frame) const {
        for (size_t i = 0; i < keys.size(); ++i) {
            if (std::fabs(keys[i].frame - frame) < kTolerance) {
                return int(i);
            }
        }

        return -1;
    }

    Key& FCurve::set(float frame, float value, Interpolation interpolation) {
        int i = find(frame);
        if (i < 0) {
            auto it = std::lower_bound(
                keys.begin(),
                keys.end(),
                frame,
                [](const Key& key, float x) {
                    return key.frame < x;
                }
            );

            Key key;
            key.frame = frame;
            key.interpolation = interpolation;
            i = int(it - keys.begin());
            keys.insert(it, key);
        }

        keys[i].value = value;
        updateHandles();
        return keys[i];
    }

    void FCurve::sortAndMerge() {
        std::stable_sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.frame < b.frame; });
        for (size_t i = 1; i < keys.size();) {
            if (keys[i].frame - keys[i - 1].frame < kTolerance) {
                keys.erase(keys.begin() + i - 1);
            } else {
                ++i;
            }
        }

        updateHandles();
    }

    void FCurve::updateHandles() {
        for (size_t i = 0; i < keys.size(); ++i) {
            Key& key = keys[i];
            if (key.handle != Handle::Auto) {
                continue;
            }

            const Key* before = i ? &keys[i - 1] : nullptr;
            const Key* after = i + 1 < keys.size() ? &keys[i + 1] : nullptr;
            float slope = 0;

            // Flat at extremes, otherwise the neighbour slope clamped so the curve cannot overshoot.
            if (before && after && (key.value - before->value) * (after->value - key.value) > 0) {
                slope = (after->value - before->value) / (after->frame - before->frame);
                float s1 = (key.value - before->value) / (key.frame - before->frame),
                      s2 = (after->value - key.value) / (after->frame - key.frame);
                float lim = 3 * std::min(std::fabs(s1), std::fabs(s2));
                slope = std::clamp(slope, -lim, lim);
            }

            key.leftX = before ? -(key.frame - before->frame) / 3 : -1;
            key.rightX = after ? (after->frame - key.frame) / 3 : 1;
            key.leftY = slope * key.leftX;
            key.rightY = slope * key.rightX;
        }
    }

    float FCurve::evaluate(float frame, float fallback) const {
        if (keys.empty()) {
            return fallback;
        }
        if (frame <= keys.front().frame) {
            return keys.front().value;
        }
        if (frame >= keys.back().frame) {
            return keys.back().value;
        }

        size_t i = std::upper_bound(
            keys.begin(),
            keys.end(),
            frame,
            [](float x, const Key& key) {
                return x < key.frame;
            }
        )
            - keys.begin() - 1;

        const Key& key = keys[i], & nextKey = keys[i + 1];
        float span = nextKey.frame - key.frame, along = (frame - key.frame) / span;
        if (key.interpolation == Interpolation::Constant) {
            return key.value;
        }
        if (key.interpolation == Interpolation::Linear) {
            return lerp(key.value, nextKey.value, along);
        }

        // Handles a third of the way along, as automatic ones are, make time run evenly.
        if (std::fabs(key.rightX / span - 1 / 3.f) < 1e-5f && std::fabs(nextKey.leftX / span + 1 / 3.f) < 1e-5f) {
            const float r = 1 - along;
            return r * r * r * key.value + 3 * r * r * along * (key.value + key.rightY) + 3 * r * along * along
                   * (nextKey.value + nextKey.leftY) + along * along
                   * along * nextKey.value;
        }

        // Keep handles inside the segment so time stays monotonic, then solve x(s) = u by bisection.
        float x1 = std::clamp(key.rightX / span, 0.f, 1.f), x2 = std::clamp(1 + nextKey.leftX / span, 0.f, 1.f),
              low = 0, high = 1,
              eased = along;
        for (int it = 0; it < 24; ++it) {
            float x = 3 * (1 - eased) * (1 - eased) * eased * x1 + 3 * (1 - eased) * eased * eased * x2 + eased
                * eased * eased;
            (x < along ? low : high) = eased;
            eased = (low + high) / 2;
        }

        float r = 1 - eased;
        return r * r * r * key.value + 3 * r * r * eased * (key.value + key.rightY) + 3 * r * eased * eased
               * (nextKey.value + nextKey.leftY) + eased * eased * eased
               * nextKey.value;
    }

    // ---- Track ----------------------------------------------------------------------------------------
    bool Track::empty() const {
        for (auto& c : curves) {
            if (!c.keys.empty()) {
                return false;
            }
        }

        return true;
    }

    Transform Track::evaluate(float frame, const Transform& rest) const {
        Transform placed;
        for (int i = 0; i < 3; ++i) {
            placed.translation[i] = curves[LocX + i].evaluate(frame, rest.translation[i]);
            placed.scale[i] = curves[SclX + i].evaluate(frame, rest.scale[i]);
        }

        // Quaternion channels are independent curves that get normalized, exactly like Blender's.
        placed.rotation = normalize(
            Quat{curves[RotW].evaluate(frame, rest.rotation.w), curves[RotX].evaluate(
                frame,
                rest.rotation.x
                 ), curves[RotY].evaluate(frame, rest.rotation.y),
                 curves[RotZ].evaluate(frame, rest.rotation.z)}
        );

        return placed;
    }

    std::vector<float> Track::keyFrames() const {
        std::vector<float> frames;
        for (auto& c : curves) {
            for (auto& key : c.keys) {
                frames.push_back(key.frame);
            }
        }

        std::sort(frames.begin(), frames.end());
        frames.erase(
            std::unique(frames.begin(), frames.end(), [](float a, float b) { return b - a < kTolerance; }),
            frames.end()
        );

        return frames;
    }

    // ---- Camera ---------------------------------------------------------------------------------------
    Quat Camera::rotation() const {
        return axisAngle({0, 0, 1}, rad(yaw)) * axisAngle({1, 0, 0}, rad(90 - pitch)) * axisAngle({0, 0, 1}, rad(roll));
    }

    Camera Camera::physical() const {
        Camera camera = *this;
        camera.ortho = false;
        if (ortho) {
            camera.fov = 8;
            camera.distance = distance * std::tan(rad(fov) / 2) / std::tan(rad(4.f));
        }

        return camera;
    }

    Camera Camera::shaken(float frame) const {
        if (shake <= 0) {
            return *this;
        }

        // Sums of unrelated slow waves: smooth, never repeating within a shot, and the same on every render.
        Camera camera = *this;
        float t = frame / 30, y = std::sin(t * 2.1f) + .6f * std::sin(t * 4.7f + 1) + .3f * std::sin(t * 11.3f + 2),
              p = std::sin(t * 1.7f + 3) + .6f * std::sin(t * 5.3f) + .3f * std::sin(t * 9.1f + 4);
        Vec3 e = eye();
        camera.yaw += y * shake * .5f;
        camera.pitch += p * shake * .5f;
        camera.target += e - camera.eye();   // turn the head, do not orbit

        return camera;
    }

    Vec3 Camera::eye() const {
        return target + rotate(rotation(), {0, 0, distance});
    }

    // ---- Document -------------------------------------------------------------------------------------
    Track* Document::track(const std::string& target, bool shape) {
        for (auto& track : tracks) {
            if (track.isShape == shape && track.target == target) {
                return &track;
            }
        }

        return nullptr;
    }

    const Track* Document::track(const std::string& target, bool shape) const {
        return const_cast<Document*>(this)->track(target, shape);
    }

    Track& Document::ensureTrack(const std::string& target, bool shape) {
        if (auto* existing = track(target, shape)) {
            return *existing;
        }

        Track track;
        track.target = target;
        track.isShape = shape;
        tracks.push_back(track);

        return tracks.back();
    }

    int Document::shapeIndex(const std::string& name) const {
        for (size_t i = 0; i < shapes.size(); ++i) {
            if (shapes[i].name == name) {
                return int(i);
            }
        }

        return -1;
    }

    static Pose evaluateTracks(const Skeleton& skeleton, const std::vector<Track>& tracks, float f) {
        Pose pose = skeleton.restPose();
        int next = 0;
        for (auto& track : tracks) {
            if (int i = track.isShape ? -1 : skeleton.find(track.target, next); i >= 0) {
                pose[size_t(i)] = track.evaluate(f, pose[size_t(i)]);
                next = i + 1;
            }
        }

        return pose;
    }

    Pose Document::evaluatePose(float frame) const {
        return evaluateTracks(skeleton, tracks, frame);
    }

    const Skeleton* Document::actorSkeleton(const std::string& name) const {
        for (size_t i = 0; i < cast.size(); ++i) {
            if (cast[i].name == name) {
                return int(i) == activeCast ? &skeleton : &cast[i].skeleton;
            }
        }

        return nullptr;
    }

    Pose Document::actorPose(const std::string& name, float frame) const {
        for (size_t i = 0; i < cast.size(); ++i) {
            if (cast[i].name == name) {
                return int(i) == activeCast ? evaluatePose(frame) : evaluateTracks(
                    cast[i].skeleton,
                    cast[i].tracks,
                    frame
                );
            }
        }

        return {};
    }

    void Document::activate(int castIndex) {
        if (castIndex == activeCast || castIndex >= int(cast.size())) {
            return;
        }

        if (activeCast >= 0) {
            CastMember& member = cast[size_t(activeCast)];
            std::vector<Track> own;
            for (auto& track : tracks) {
                if (!track.isShape) {
                    own.push_back(std::move(track));
                }
            }

            member.skeleton = skeleton;
            member.tracks = std::move(own);
        }

        std::erase_if(tracks, [](const Track& track) { return !track.isShape; });
        activeCast = castIndex;
        if (castIndex < 0) {
            return;
        }

        CastMember& member = cast[size_t(castIndex)];
        skeleton = member.skeleton;
        tracks.insert(tracks.begin(), member.tracks.begin(), member.tracks.end());
        member.tracks.clear();
    }

    Transform Document::evaluateShape(size_t i, float frame, const Pose* activeWorld) const {
        const Shape& shape = shapes[i];
        Transform transform = shape.base;
        if (auto* path = track(shape.name, true)) {
            transform = path->evaluate(frame, transform);
        }
        if (shape.attachBone.empty()) {
            return transform;
        }

        bool act = shape.attachActor == activeName();
        const Skeleton* body = act ? &skeleton : actorSkeleton(shape.attachActor);

        int bone = body ? body->find(shape.attachBone) : -1;
        if (bone < 0) {
            return transform;
        }
        if (act && activeWorld) {
            return (*activeWorld)[size_t(bone)] * transform;
        }

        return body->toWorld(act ? evaluatePose(frame) : actorPose(shape.attachActor, frame))[size_t(bone)] * transform;
    }

    void Shape::bounds(Vec3& from, Vec3& to) const {
        from = {-.5f, -.5f, -.5f};
        to = {.5f, .5f, .5f};

        if (kind == ShapeKind::Model && length(high - low) > 0) {
            from = low;
            to = high;
        } else if (mesh && !mesh->positions.empty()) {
            from = to = mesh->positions[0];
            for (auto& p : mesh->positions) {
                for (int k = 0; k < 3; ++k) {
                    from[k] = std::min(from[k], p[k]);
                    to[k] = std::max(to[k], p[k]);
                }
            }
        }
    }

    std::vector<Transform> ropeParts(const Shape& shape, const Transform& from, const Vec3* to) {
        std::vector<Transform> out;
        if (from.scale.x < .05f || shape.base.scale.x < .01f) {
            return out;
        }

        const float length0 = std::max(from.scale.z, 1.f);
        const Vec3 start = from.translation, finish = to ? *to : start + Vec3{0, 0, -length0};

        // Slack hangs as a parabola, whose length is close to d + 8h²/3d.
        const float d = length(finish - start), sag = length0 > d ? std::min(
            std::sqrt(std::max(d, 1.f) * (length0 - d) * .375f),
            length0 / 2
            ) : 0;

        constexpr int kFine = 192;
        std::vector<Vec3> points;

        std::vector<float> along{0};
        for (int i = 0; i <= kFine; ++i) {
            const float u = float(i) / kFine;
            points.push_back(mix(start, finish, u) - Vec3{0, 0, 4 * sag * u * (1 - u)});
            if (i) {
                along.push_back(along.back() + length(points[size_t(i)] - points[size_t(i) - 1]));
            }
        }

        const float total = along.back(), part = total / kRopeParts;
        auto at = [&](float x) {
            size_t i = size_t(std::lower_bound(along.begin(), along.end(), x) - along.begin());
            i = std::clamp<size_t>(i, 1, kFine);
            return mix(
                points[i - 1],
                points[i],
                clamp01((x - along[i - 1]) / std::max(along[i] - along[i - 1], 1e-5f))
            );
        };

        // Pulled further than it is long, the pieces grow instead of coming apart.
        const float grow = std::max(1.f, total / std::max(shape.base.scale.z, 1.f));
        for (int i = 0; i < kRopeParts; ++i) {
            const Vec3 x = at(part * float(i)), y = at(part * float(i + 1));
            out.push_back(
                {(x + y) * .5f, length(y - x) > 1e-4f ? fromTo(
                    {0, 0, 1},
                    y - x
                 ) : Quat{}, Vec3{shape.base.scale.x, shape.base.scale.x, ropePart(shape)} *grow}
            );
        }

        return out;
    }

    std::string VfxEvent::label() const {
        if (!name.empty()) {
            return name;
        }
        return source.empty() ? kVfxNames[int(kind)] : source;
    }

    Look Document::evaluateLook(size_t i, float frame) const {
        const Shape& shape = shapes[i];
        Look look{shape.intensity, shape.color, shape.visible ? 1.f : 0.f};

        if (auto* settings = track("look:" + shape.name, true)) {
            look.brightness = std::max(0.f, settings->curves[LookBrightness].evaluate(frame, look.brightness));

            look.shown = settings->curves[LookShown].evaluate(frame, look.shown);
            for (int c = 0; c < 3; ++c) {
                look.color[c] = clamp01(settings->curves[size_t(LookRed + c)].evaluate(frame, look.color[c]));
            }
        }

        return look;
    }

    float Document::evaluateSlider(
        const std::vector<Track>& from,
        const std::string& target,
        float frame,
        float fallback
    ) const {
        for (auto& track : from) {
            if (track.target == target) {
                return track.curves[0].evaluate(frame, fallback);
            }
        }

        return fallback;
    }

    Camera Document::evaluateCamera(float frame) const {
        if (camera.empty()) {
            return {};
        }
        if (frame <= camera.front().frame) {
            return camera.front().camera;
        }

        for (size_t i = 0; i + 1 < camera.size(); ++i) {
            auto& before = camera[i], & after = camera[i + 1];
            if (frame >= after.frame && !(frame == after.frame && !after.cut)) {
                continue;
            }
            if (after.cut) {
                return before.camera;
            }

            float along = (frame - before.frame) / std::max(after.frame - before.frame, kTolerance);
            if (!before.straight) {
                along = along * along * (3 - 2 * along);
            }

            Camera view = before.camera;
            view.target = mix(before.camera.target, after.camera.target, along);
            view.yaw = lerp(before.camera.yaw, after.camera.yaw, along);
            view.pitch = lerp(before.camera.pitch, after.camera.pitch, along);
            view.distance = lerp(before.camera.distance, after.camera.distance, along);
            view.fov = lerp(before.camera.fov, after.camera.fov, along);

            view.shake = lerp(
                before.camera.shake,
                after.camera.shake,
                along
            );

            view.roll = lerp(before.camera.roll, after.camera.roll, along);
            return view;
        }

        return camera.back().camera;
    }

    void Document::insertKey(
        const std::string& target,
        bool shape,
        float frame,
        const Transform& transform,
        unsigned channels,
        Interpolation interpolation
    ) {
        Track& track = ensureTrack(target, shape);
        if (channels & KeyLoc) {
            for (int i = 0; i < 3; ++i) {
                track.curves[LocX + i].set(frame, transform.translation[i], interpolation);
            }
        }

        if (channels & KeyScl) {
            for (int i = 0; i < 3; ++i) {
                track.curves[SclX + i].set(
                    frame,
                    transform.scale[i],
                    interpolation
                );
            }
        }

        if (channels & KeyRot) {
            // q and -q are the same rotation. Stay on the side of the nearest existing key, so the curves
            // take the short way round.
            Quat rotation = transform.rotation;
            auto& w = track.curves[RotW].keys;

            const Key* near = nullptr;
            for (auto& key : w) {
                if (std::fabs(key.frame - frame) > kTolerance
                    && (!near || std::fabs(key.frame - frame) < std::fabs(near->frame - frame))) {
                    near = &key;
                }
            }

            if (near) {
                float nf = near->frame;
                Quat n{near->value, track.curves[RotX].evaluate(nf, 0), track.curves[RotY].evaluate(nf, 0),
                       track.curves[RotZ].evaluate(nf, 0)};
                if (dot(n, rotation) < 0) {
                    rotation = -rotation;
                }
            }

            const float v[4] = {rotation.w, rotation.x, rotation.y, rotation.z};
            for (int i = 0; i < 4; ++i) {
                track.curves[RotW + i].set(frame, v[i], interpolation);
            }
        }
    }

    void Document::removeEmptyTracks() {
        std::erase_if(tracks, [](const Track& track) { return track.empty(); });
    }

    void Document::sortMarkers() {
        std::stable_sort(markers.begin(), markers.end(), [](auto& a, auto& b) { return a.frame < b.frame; });
        std::stable_sort(camera.begin(), camera.end(), [](auto& a, auto& b) { return a.frame < b.frame; });
        std::stable_sort(sounds.begin(), sounds.end(), [](auto& a, auto& b) { return a.frame < b.frame; });
    }

    int Document::simplify(float tolerance) {
        int removed = 0;
        for (auto& track : tracks) {
            for (int channel = 0; channel < ChannelCount; ++channel) {
                auto& keys = track.curves[channel].keys;
                if (keys.size() < 3 || std::any_of(
                    keys.begin(),
                    keys.end(),
                    [](auto& k) {
                        return k.interpolation != Interpolation::Linear;
                    }
                    )) {
                    continue;   // steps are meant, and curves would turn into corners
                }

                // Locations are in game units, so allow a proportionally larger error there.
                float allowed = channel <= LocZ ? tolerance * 50 : tolerance;
                std::vector<bool> keep(keys.size(), false);
                keep.front() = keep.back() = true;

                std::vector<std::pair<size_t, size_t>> pending{{0, keys.size() - 1}};   // Douglas-Peucker
                while (!pending.empty()) {
                    auto [a, b] = pending.back();
                    pending.pop_back();
                    float worst = allowed;

                    size_t at = 0;
                    for (size_t i = a + 1; i < b; ++i) {
                        float u = (keys[i].frame - keys[a].frame) / (keys[b].frame - keys[a].frame);
                        float e = std::fabs(keys[i].value - lerp(keys[a].value, keys[b].value, u));
                        if (e > worst) {
                            worst = e;
                            at = i;
                        }
                    }

                    if (at) {
                        keep[at] = true;
                        pending.push_back({a, at});
                        pending.push_back({at, b});
                    }
                }

                std::vector<Key> out;
                for (size_t i = 0; i < keys.size(); ++i) {
                    if (keep[i]) {
                        out.push_back(keys[i]);
                        out.back().interpolation = Interpolation::Linear;
                    }
                }

                removed += int(keys.size() - out.size());
                keys = out;
                track.curves[channel].updateHandles();
            }
        }

        return removed;
    }

    void recast(
        Document& document,
        size_t i,
        const std::string& ref,
        const std::string& person,
        const Skeleton& skeleton
    ) {
        CastMember& member = document.cast[i];
        member.ref = ref;
        member.person = person == member.name ? "" : person;

        const Skeleton to = withPlacement(
            skeleton,
            member.skeleton.bones.empty()
            || member.skeleton.bones[0].name != kPlaceBone ? Transform{} : member.skeleton.bones[0].rest
        );

        auto same = [](const Bone& a, const Bone& b) {
            return a.name == b.name && a.parent == b.parent
                   && length(a.rest.translation - b.rest.translation) < 1e-3f
                   && angleBetween(a.rest.rotation, b.rest.rotation) < 1e-3f;
        };

        if (std::equal(
            to.bones.begin(),
            to.bones.end(),
            member.skeleton.bones.begin(),
            member.skeleton.bones.end(),
            same
            )) {
            return;
        }

        std::map<std::string, std::string> names;   // in the old skeleton, in the new one
        for (auto& bone : member.skeleton.bones) {
            for (auto& target : to.bones) {
                if (target.name == bone.name || canonicalBoneName(target.name) == canonicalBoneName(bone.name)) {
                    names[bone.name] = target.name;
                    break;
                }
            }
        }

        Document out;
        out.skeleton = to;

        std::map<float, Pose> poses;
        for (auto& track : member.tracks) {
            if (names.count(track.target) && track.target != kPlaceBone) {
                for (float f : track.keyFrames()) {
                    poses[f];
                }
            }
        }

        for (auto& [f, p] : poses) {
            p = retarget(member.skeleton, evaluateTracks(member.skeleton, member.tracks, f), to);
        }

        for (auto& track : member.tracks) {
            if (track.target == kPlaceBone || !names.count(track.target)) {
                out.tracks.push_back(track);
                continue;
            }   // where they stand, and faces

            const std::string& name = names[track.target];
            const int bone = to.find(name);

            const auto& location = track.curves[LocX], & scaling = track.curves[SclX];
            for (float frame : track.keyFrames()) {
                const Pose& pose = poses[frame];
                unsigned mask = 0;

                Interpolation in = Interpolation::Bezier;
                for (int c = 0; c < ChannelCount; ++c) {
                    if (int k = track.curves[size_t(c)].find(frame); k >= 0) {
                        mask |= c <= LocZ ? KeyLoc : c <= RotZ ? KeyRot
                            : KeyScl;

                        in = track.curves[size_t(c)].keys[size_t(k)].interpolation;
                    }
                }

                if (location.keys.empty()) {
                    mask &= ~unsigned(KeyLoc);
                }
                if (scaling.keys.empty()) {
                    mask &= ~unsigned(KeyScl);
                }

                out.insertKey(name, false, frame, pose[size_t(bone)], mask, in);
            }
        }

        member.skeleton = to;
        member.tracks = std::move(out.tracks);
    }

    // ---- History --------------------------------------------------------------------------------------
    static size_t sizeOf(const Document& document, std::set<const void*>& shared) {
        size_t bytes = 0;
        auto add = [&](const std::vector<Track>& tracks) {
            for (auto& track : tracks) {
                for (auto& c : track.curves) {
                    bytes += c.keys.size() * sizeof(Key);
                }
            }
        };

        add(document.tracks);
        for (auto& member : document.cast) {
            if (shared.insert(&member.tracks.get()).second) {
                add(member.tracks);
            }
        }

        return bytes;
    }

    void History::push(const Document& before, std::string label) {
        undo_.emplace_back(before, std::move(label));
        redo_.clear();

        // Every step is a whole copy, and a long imported clip can hold hundreds of thousands of keys.
        size_t bytes = 0, keep = 0;
        std::set<const void*> shared;
        for (auto it = undo_.rbegin(); it != undo_.rend() && keep < kLimit; ++it, ++keep) {
            if (bytes += sizeOf(it->first, shared); bytes > kBytes && keep >= kAtLeast) {
                break;
            }
        }

        undo_.erase(undo_.begin(), undo_.end() - std::ptrdiff_t(keep));
    }

    bool History::undo(Document& current) {
        if (undo_.empty()) {
            return false;
        }

        redo_.emplace_back(current, undo_.back().second);
        current = undo_.back().first;
        undo_.pop_back();

        return true;
    }

    bool History::redo(Document& current) {
        if (redo_.empty()) {
            return false;
        }

        undo_.emplace_back(current, redo_.back().second);
        current = redo_.back().first;
        redo_.pop_back();

        return true;
    }
}   // namespace bb
