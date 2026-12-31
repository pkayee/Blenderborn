#include "blenderborn/stage/replay.h"

#include <cstdio>
#include <cstdlib>
#include <set>

#include "blenderborn/stage/face.h"
#include "blenderborn/core/text.h"

namespace bb {
    namespace {
        constexpr size_t kMostEffects = 600, kMostFlights = 120, kMostSounds = 1500;
        constexpr float kNear = 250;   // units between a sound and whoever makes it
        Transform between(const Transform& a, const Transform& b, float along) {
            Quat rotation = b.rotation;
            if (dot(a.rotation, rotation) < 0) {
                rotation = -rotation;
            }

            return {mix(a.translation, b.translation, along),
                    normalize(
                        Quat{lerp(a.rotation.w, rotation.w, along), lerp(a.rotation.x, rotation.x, along),
                             lerp(
                                 a.rotation.y,
                                 rotation.y,
                                 along
                             ), lerp(
                                 a.rotation.z,
                                 rotation.z,
                                 along
                             )}
                    ),
                    mix(a.scale, b.scale, along)};
        }

        // Half the angle between two orientations, for small ones. Works on the difference, so it stays exact near zero.
        float halfAngle(Quat a, Quat b) {
            if (dot(a, b) < 0) {
                b = -b;
            }
            const Quat d{a.w - b.w, a.x - b.x, a.y - b.y, a.z - b.z};
            return std::sqrt(dot(d, d));
        }

        // How fast each of the ten channels changes at a moment, per frame.
        struct Speeds {
            float value[ChannelCount];
        };
        void channels(const Transform& transform, float (& c)[ChannelCount]) {
            const float v[ChannelCount] = {transform.translation.x, transform.translation.y, transform.translation.z,
                                           transform.rotation.w, transform.rotation.x, transform.rotation.y,
                                           transform.rotation.z, transform.scale.x, transform.scale.y,
                                           transform.scale.z};
            std::copy(v, v + ChannelCount, c);
        }

        // Writes smooth keys for one value on every frame, beginning at `first`. A recorded movement is a chain of soft
        // curves, and those need about a quarter of the keys that straight lines would. Channels that never leave their rest
        // are left out.
        size_t writeKeys(
            Track& track,
            int first,
            std::vector<Transform>& values,
            const Transform& rest,
            float units,
            float radians
        ) {
            bool moves = false, rotation = false, scales = false;
            Quat last = rest.rotation;

            for (auto& transform : values) {
                moves |= length(transform.translation - rest.translation) > .01f;
                rotation |= halfAngle(transform.rotation, rest.rotation) > 5e-4f;

                scales |= std::fabs(transform.scale.x - rest.scale.x) > 1e-3f;
                if (dot(last, transform.rotation) < 0) {
                    transform.rotation = -transform.rotation;
                }

                last = transform.rotation;
            }

            if (!moves && !rotation && !scales) {
                return 0;
            }

            const size_t count = values.size();
            auto speed = [&](size_t i) {
                const size_t first = i ? i - 1 : 0, last = std::min(i + 1, count - 1);
                float p[ChannelCount], q[ChannelCount];
                channels(values[first], p);
                channels(values[last], q);

                Speeds speeds{};
                for (int c = 0; c < ChannelCount; ++c) {
                    speeds.value[c] = last > first ? (q[c] - p[c]) / float(last - first) : 0;
                }

                return speeds;
            };

            std::vector<char> keep(count, 0);
            keep.front() = keep.back() = 1;

            std::vector<std::pair<size_t, size_t>> pending{{0, count - 1}};
            while (!pending.empty()) {
                const auto [a, b] = pending.back();
                pending.pop_back();
                if (b - a < 2) {
                    continue;
                }

                const Speeds speeds = speed(a), speedsAfter = speed(b);
                float firstParts[ChannelCount], secondParts[ChannelCount], worst = 1;
                channels(values[a], firstParts);
                channels(values[b], secondParts);
                const float span = float(b - a);

                size_t at = 0;
                for (size_t i = a + 1; i < b; ++i) {
                    const float u = float(i - a) / span, w = 1 - u, k0 = w * w * (1 + 2 * u), k1 = u * u * (3 - 2 * u),
                                m0 = u * w * w * span, m1 = -u * u * w * span;
                    float x[ChannelCount], is[ChannelCount];
                    channels(values[i], is);

                    for (int c = 0; c < ChannelCount; ++c) {
                        x[c] = k0 * firstParts[c] + k1 * secondParts[c] + m0 * speeds.value[c] + m1
                            * speedsAfter.value[c];
                    }

                    const float error = std::max(
                        {length(Vec3{x[0], x[1], x[2]} - values[i].translation) / units,
                         2 * halfAngle(normalize(Quat{x[3], x[4], x[5], x[6]}), values[i].rotation) / radians,
                         std::fabs(x[7] - is[7]) / .005f}
                    );

                    if (error > worst) {
                        worst = error;
                        at = i;
                    }
                }

                if (at) {
                    keep[at] = 1;
                    pending.push_back({a, at});
                    pending.push_back({at, b});
                }
            }

            std::vector<size_t> on;
            for (size_t i = 0; i < count; ++i) {
                if (keep[i]) {
                    on.push_back(i);
                }
            }

            for (size_t key = 0; key < on.size(); ++key) {
                const Speeds speeds = speed(on[key]);
                float is[ChannelCount];
                channels(values[on[key]], is);

                const float before = key ? float(on[key] - on[key - 1]) / 3 : 1,
                            after = key + 1 < on.size() ? float(on[key + 1] - on[key]) / 3 : 1;
                for (int channel = 0; channel < ChannelCount; ++channel) {
                    if (channel <= LocZ ? moves : channel <= RotZ ? rotation
                        : scales) {
                        track.curves[size_t(channel)].keys.push_back(
                            {float(first + int(on[key])), is[channel], Interpolation::Bezier,
                             Handle::Free, -before, -before * speeds.value[channel], after,
                             after * speeds.value[channel]}
                        );
                    }
                }
            }

            size_t n = 0;
            for (auto& c : track.curves) {
                n += c.keys.size();
            }

            return n;
        }
    }   // namespace

    // ---------------------------------------------------------------- effects at a place
    std::string SpotEffect::source() const {
        char text[200];
        std::snprintf(
            text,
            sizeof text,
            "|%.2f %.2f %.2f|%.5f %.5f %.5f %.5f|%.3f",
            double(at.translation.x),
            double(at.translation.y),
            double(at.translation.z),
            double(at.rotation.w),
            double(at.rotation.x),
            double(at.rotation.y),
            double(at.rotation.z),
            double(at.scale.x)
        );

        return "spot:" + model + text;
    }

    bool SpotEffect::parse(const std::string& source, SpotEffect& out) {
        if (!source.starts_with("spot:")) {
            return false;
        }

        const size_t bar = source.find('|');
        if (bar == std::string::npos) {
            return false;
        }

        SpotEffect spot;
        float numbers[8];

        const char* text = source.c_str() + bar;
        for (float& x : numbers) {
            while (*text == '|' || *text == ' ') {
                ++text;
            }

            char* end = nullptr;
            x = std::strtof(text, &end);
            if (end == text || !std::isfinite(x)) {
                return false;
            }

            text = end;
        }

        spot.model = source.substr(5, bar - 5);
        spot.at = {{numbers[0], numbers[1], numbers[2]},
            normalize(Quat{numbers[3], numbers[4], numbers[5], numbers[6]}), {numbers[7], numbers[7], numbers[7]}};
        if (spot.model.empty()) {
            return false;
        }

        out = std::move(spot);
        return true;
    }

    std::vector<size_t> neededKeys(
        const std::vector<float>& frames,
        const std::vector<Transform>& values,
        float units,
        float radians
    ) {
        std::vector<size_t> out;
        if (frames.empty()) {
            return out;
        }

        std::vector<char> keep(frames.size(), 0);
        keep.front() = keep.back() = 1;

        std::vector<std::pair<size_t, size_t>> pending{{0, frames.size() - 1}};
        while (!pending.empty()) {
            const auto [a, b] = pending.back();
            pending.pop_back();
            float worst = 1;

            size_t at = 0;
            for (size_t i = a + 1; i < b; ++i) {
                const Transform transform = between(
                    values[a],
                    values[b],
                    (frames[i] - frames[a]) / (frames[b] - frames[a])
                );

                const float error = std::max(
                    {length(transform.translation - values[i].translation) / units, 2 * halfAngle(
                        transform.rotation,
                        values[i].rotation
                     ) / radians,
                     std::fabs(transform.scale.x - values[i].scale.x) / .005f}
                );

                if (error > worst) {
                    worst = error;
                    at = i;
                }
            }

            if (at) {
                keep[at] = 1;
                pending.push_back({a, at});
                pending.push_back({at, b});
            }
        }

        for (size_t i = 0; i < frames.size(); ++i) {
            if (keep[i]) {
                out.push_back(i);
            }
        }

        return out;
    }

    // ---------------------------------------------------------------- what is kept while recording
    void ReplayTake::Log::put(int frame, const Transform& transform) {
        auto q = [](float x) { return int16_t(std::lround(std::clamp(x, -1.f, 1.f) * 32767)); };
        kept.push_back(
            {frame, transform.translation, transform.scale.x,
             {q(transform.rotation.w), q(transform.rotation.x), q(transform.rotation.y),
              q(transform.rotation.z)}}
        );
    }

    void ReplayTake::Log::add(int frame, const Transform& transform, float units, float half) {
        if (!kept.empty()) {
            const auto& last = kept.back();
            const Quat had = normalize(
                Quat{float(last.rotation[0]), float(last.rotation[1]), float(last.rotation[2]),
                     float(last.rotation[3])}
            );

            if (length(last.translation - transform.translation) < units && halfAngle(
                had,
                transform.rotation
                ) < half && std::fabs(last.scale - transform.scale.x) < 1e-3f) {
                now = transform;
                at = frame;
                still = true;
                return;
            }

            if (still) {
                put(at, now);   // it stood still until here
            }
        }

        put(frame, transform);
        now = transform;
        at = frame;
        still = false;
    }

    void ReplayTake::Log::series(std::vector<float>& frames, std::vector<Transform>& values) const {
        frames.clear();
        values.clear();

        for (auto& sample : kept) {
            frames.push_back(float(sample.frame));

            values.push_back(
                {sample.translation,
                 normalize(
                     Quat{float(sample.rotation[0]), float(sample.rotation[1]), float(sample.rotation[2]),
                          float(sample.rotation[3])}
                 ),
                 {sample.scale, sample.scale, sample.scale}}
            );
        }
    }

    std::vector<Transform> ReplayTake::Log::everyFrame() const {
        std::vector<float> frames;
        std::vector<Transform> values, out;
        series(frames, values);

        for (size_t i = 0; i < values.size(); ++i) {
            if (i) {
                for (int k = kept[i - 1].frame + 1; k < kept[i].frame; ++k) {
                    out.push_back(
                        between(
                            values[i - 1],
                            values[i],
                            (float(k) - frames[i - 1]) / (frames[i] - frames[i - 1])
                        )
                    );
                }
            }

            out.push_back(values[i]);
        }

        return out;
    }

    void ReplayTake::Slide::add(int frame, float value) {
        if (!kept.empty()) {
            if (std::fabs(kept.back().second - value) < .02f) {
                now = value;
                at = frame;
                still = true;
                return;
            }

            if (still) {
                kept.push_back({at, now});
            }
        }

        kept.push_back({frame, value});
        now = value;
        at = frame;
        still = false;
    }

    ReplayTake::ReplayTake(std::string place, Vec3 origin, float heading, float hour)
        : place_(std::move(place))
        , origin_(origin)
        , heading_(heading)
        , hour_(hour)
        , hourNow_(hour) {}

    int ReplayTake::join(const std::string& ref, const std::string& name, const Skeleton& skeleton) {
        Person person;
        person.ref = ref;
        person.name = name.empty() ? "Someone" : name;

        const std::string base = person.name;
        for (int n = 2; std::any_of(cast_.begin(), cast_.end(), [&](auto& c) { return c.name == person.name; }); ++n) {
            person.name = base + " " + std::to_string(n);
        }

        person.skeleton = withPlacement(skeleton);
        person.bones.resize(person.skeleton.bones.size());
        person.face.resize(faceSliders().size());
        cast_.push_back(std::move(person));

        return int(cast_.size()) - 1;
    }

    void ReplayTake::begin(float seconds, Vec3 eye, Quat view, float fov) {
        last_ = std::max(last_, seconds);
        for (auto& person : cast_) {
            person.seen = false;
        }
        for (auto& seen : effects_) {
            seen.fresh = false;
        }
        for (auto& flight : flights_) {
            flight.fresh = false;
        }
        for (auto& s : spots_) {
            s.second = false;
        }

        // As an editor camera, which circles a point in front of it.
        const Vec3 to = rotate(view, {0, 0, -1}), up = rotate(view, {0, 1, 0});
        Camera camera;
        camera.distance = 150;
        camera.target = eye + to * camera.distance;
        camera.fov = std::clamp(fov, 1.f, 170.f);
        camera.pitch = deg(std::asin(std::clamp(-to.z, -1.f, 1.f)));
        camera.yaw = std::hypot(to.x, to.y) > 1e-4f ? deg(std::atan2(-to.x, to.y)) : deg(std::atan2(-up.x, up.y));
        camera.roll = 0;

        if (begun_) {
            camera.yaw += 360 * std::round((cameraNow_.yaw - camera.yaw) / 360);   // the short way round
        }

        cameraNow_ = camera;
        if (!begun_) {
            cameraBefore_ = camera;
        }
    }

    void ReplayTake::actor(int who, const Pose& pose, const std::vector<float>& face, bool armed) {
        if (who < 0 || who >= int(cast_.size())) {
            return;
        }

        Person& person = cast_[size_t(who)];
        if (pose.size() != person.bones.size()) {
            return;
        }

        person.now = pose;
        person.faceNow = face;
        person.seen = true;
        person.armed |= armed;
        person.faceNow.resize(person.face.size());

        if (!person.here) {
            person.before = person.now;
            person.faceBefore = person.faceNow;
        }
    }

    template <class T>
    T* ReplayTake::current(std::map<uint64_t, size_t>& ids, std::vector<T>& list, uint64_t id) {
        const auto i = ids.find(id);
        return i == ids.end() || !list[i->second].open ? nullptr : &list[i->second];
    }

    void ReplayTake::effect(
        uint64_t id,
        int who,
        const std::string& source,
        const std::string& bone,
        const std::string& name
    ) {
        if (who < 0 || who >= int(cast_.size()) || source.empty()) {
            return;
        }

        Seen* seen = current(effectIds_, effects_, id);
        if (seen && (seen->source != source || seen->who != who)) {
            seen->open = false;
            seen = nullptr;   // the game used the same memory again
        }

        if (!seen) {
            // A spell that keeps hitting starts the same effect over and over. That is one long effect, not fifty.
            for (size_t i = effects_.size(); i-- > 0 && !seen;) {
                Seen& record = effects_[i];
                if (record.who == who && record.source == source && record.bone == bone
                    && frameNow() - record.to < 6) {
                    effectIds_[id] = i;
                    seen = &record;
                    record.open = true;
                }
            }
        }

        if (!seen) {
            if (effects_.size() >= kMostEffects) {
                return;
            }

            effectIds_[id] = effects_.size();
            effects_.push_back({who, source, bone, name, frameNow(), frameNow()});
            seen = &effects_.back();
            seen->first = !begun_;
        }

        seen->fresh = true;
        seen->to = frameNow();
    }

    void ReplayTake::spot(uint64_t id, const SpotEffect& spot, float seconds, const std::string& name) {
        const bool known = spots_.count(id) > 0;
        spots_[id] = true;
        if (known || !begun_ || placed_.size() >= kMostEffects) {
            return;   // what was there before is over soon
        }

        VfxEvent effect;
        effect.source = spot.source();
        effect.name = name;
        effect.bone.clear();
        effect.duration = std::clamp(seconds, .2f, 10.f) * kFps;
        placed_.push_back({frameNow(), effect});
    }

    bool isPlaceholder(const std::string& model) {
        const std::string path = gamePath(model);
        return path.find("emptyobject") != path.npos;
    }

    void ReplayTake::flying(
        uint64_t id,
        const std::string& model,
        const std::string& name,
        const Transform& at,
        const std::string& explosion
    ) {
        if (model.empty()) {
            return;
        }

        Flight* flight = current(flightIds_, flights_, id);
        if (flight && flight->model != model) {
            flight->open = false;
            flight = nullptr;
        }

        if (!flight) {
            if (flights_.size() >= kMostFlights) {
                return;
            }

            flightIds_[id] = flights_.size();
            flights_.push_back({});
            flight = &flights_.back();
            flight->model = model;
            flight->name = name;
            flight->explosion = explosion;
            flight->from = frameNow();

            flight->before = at;
        }

        flight->now = at;
        flight->fresh = true;
        flight->to = frameNow();
    }

    void ReplayTake::end() {
        const float now = frameNow(), was = begun_ ? next_ : now;
        if (!begun_) {
            frame_ = -1;
        }

        // The game draws whenever it is ready. Frames of the film are evenly spaced, so each is worked out from the two
        // pictures around it. Without this, movement would stutter.
        while (float(frame_ + 1) <= now + 1e-3f) {
            const int frame = ++frame_;
            const float along = now > was ? clamp01((float(frame) - was) / (now - was)) : 1;

            for (auto& person : cast_) {
                if (!person.seen) {
                    continue;
                }
                for (size_t b = 0; b < person.bones.size(); ++b) {
                    person.bones[b].add(frame, between(person.before[b], person.now[b], along), b ? .01f : .03f, 4e-4f);
                }
                for (size_t s = 0; s < person.face.size(); ++s) {
                    person.face[s].add(frame, lerp(person.faceBefore[s], person.faceNow[s], along));
                }
            }

            for (auto& flight : flights_) {
                if (flight.open && flight.fresh) {
                    flight.path.add(frame, between(flight.before, flight.now, along), .05f, 1e-3f);
                }
            }

            Camera camera = cameraNow_;
            const bool cut = length(cameraNow_.eye() - cameraBefore_.eye()) > 300;
            if (!cut) {
                camera.target = mix(cameraBefore_.target, cameraNow_.target, along);
                camera.yaw = lerp(cameraBefore_.yaw, cameraNow_.yaw, along);

                camera.pitch = lerp(cameraBefore_.pitch, cameraNow_.pitch, along);
                camera.fov = lerp(cameraBefore_.fov, cameraNow_.fov, along);
            }

            cameras_.push_back(camera);
            cuts_.push_back(cut && frame > 0);
            cameraBefore_ = cut ? cameraNow_ : cameraBefore_;
        }

        for (auto& person : cast_) {
            if (person.seen) {
                person.before = person.now;
                person.faceBefore = person.faceNow;
                person.had = true;
            }
        }

        for (auto& person : cast_) {
            person.here = person.seen;
        }

        for (auto& seen : effects_) {
            if (seen.open && !seen.fresh) {
                seen.open = false;
            }
        }

        for (auto& flight : flights_) {
            if (flight.open && !flight.fresh) {
                flight.open = false;
            }
            flight.before = flight.now;
        }

        for (auto i = spots_.begin(); i != spots_.end();) {
            i = i->second ? std::next(i) : spots_.erase(i);
        }

        cameraBefore_ = cameraNow_;
        next_ = now;
        begun_ = true;
    }

    void ReplayTake::sound(uint64_t file, float volume, const Vec3* at) {
        if (heard_.size() >= kMostSounds || !begun_) {
            return;
        }

        int who = -1;
        float best = kNear;

        if (at) {
            for (size_t i = 0; i < cast_.size(); ++i) {
                if (cast_[i].now.empty()) {
                    continue;
                }

                // From feet to head: a voice and a footstep belong to the same person.
                const Vec3 p = cast_[i].now[0].translation;
                const float d = length(*at - Vec3{p.x, p.y, std::clamp(at->z, p.z, p.z + 130)});
                if (d < best) {
                    best = d;
                    who = int(i);
                }
            }
        }

        if (at && who < 0) {
            volume *= std::min(1.f, 400 / std::max(1.f, length(*at - cameraNow_.eye())));   // something in the distance
        }

        for (size_t i = heard_.size(); i-- > 0 && frameNow() - heard_[i].frame < 2;) {
            if (heard_[i].file == file && heard_[i].who == who) {
                return;   // resumed, not new
            }
        }

        heard_.push_back({frameNow(), file, who, std::clamp(volume, 0.f, 4.f)});
    }

    void ReplayTake::subtitle(int who, const std::string& text) {
        if (!text.empty() && begun_) {
            said_.push_back({frameNow(), who, text});
        }
    }

    void ReplayTake::mark() {
        marks_.push_back(frameNow());
    }

    std::vector<uint64_t> ReplayTake::soundsHeard() const {
        std::set<uint64_t> s;
        for (auto& heard : heard_) {
            s.insert(heard.file);
        }
        return {s.begin(), s.end()};
    }

    // ---------------------------------------------------------------- the project
    Document ReplayTake::finish(
        const std::string& name,
        const std::map<uint64_t, SoundSource>& files,
        Result* result
    ) const {
        Result counts;
        Document document;
        document.name = name;
        document.fps = kFps;
        document.start = 0;
        document.end = std::max(1, frame_);
        document.loop = false;
        document.stageName = place_;
        document.stagePlace = area_;
        document.stageOrigin = origin_;
        document.stageHeading = heading_;
        std::vector<float> frames;
        std::vector<Transform> values;
        std::vector<char> talks(cast_.size(), 0);

        std::vector<std::string> names(cast_.size());   // empty for anyone who was never really there
        for (size_t i = 0; i < cast_.size(); ++i) {
            const Person& person = cast_[i];
            if (!person.had || person.bones[0].kept.empty()) {
                continue;
            }

            names[i] = person.name;
            CastMember member;
            member.name = person.name;
            member.ref = person.ref;
            member.skeleton = person.skeleton;
            std::vector<Track> tracks;
            member.skeleton.bones[0].rest = person.bones[0].everyFrame().front();

            for (size_t bone = 0; bone < person.bones.size(); ++bone) {
                values = person.bones[bone].everyFrame();
                counts.samples += person.bones[bone].kept.size();
                Track track;
                track.target = person.skeleton.bones[bone].name;

                // A third of a degree off at most. Nobody sees it, and it saves most keys.
                if (const size_t count =
                        writeKeys(
                            track,
                            person.bones[bone].kept.front().frame,
                            values,
                            member.skeleton.bones[bone].rest,
                            bone ? .06f : .25f,
                            bone ? .005f : .004f
                        )) {
                    counts.keys += count;
                    tracks.push_back(std::move(track));
                }
            }

            for (size_t slider = 0; slider < person.face.size(); ++slider) {
                const auto& kept = person.face[slider].kept;
                if (std::none_of(kept.begin(), kept.end(), [](auto& x) { return x.second > .03f; })) {
                    continue;
                }

                frames.clear();
                values.clear();
                for (auto& x : kept) {
                    frames.push_back(float(x.first));
                    values.push_back({{x.second, 0, 0}, {}, {1, 1, 1}});
                }

                Track track;
                track.target = "face:" + std::string(faceSliders()[slider].name);
                for (size_t n : neededKeys(frames, values, .04f, 1)) {
                    track.curves[0].keys.push_back({frames[n], values[n].translation.x, Interpolation::Linear});
                    ++counts.keys;
                }

                track.curves[0].updateHandles();
                tracks.push_back(std::move(track));
                talks[i] |= faceSliders()[slider].group == FaceSlider::Mouth;
            }

            if (person.armed) {
                Track track;
                track.target = kArmedTrack;
                track.curves[0].keys.push_back({0, 1, Interpolation::Constant});
                tracks.push_back(std::move(track));
            }

            member.tracks = std::move(tracks);
            document.cast.push_back(std::move(member));
        }

        auto who = [&](int i) { return i < 0 || i >= int(names.size()) ? std::string() : names[size_t(i)]; };

        // The camera, as the player saw it.
        size_t begin = 0;
        for (size_t i = 1; i <= cameras_.size(); ++i) {
            if (i < cameras_.size() && !cuts_[i]) {
                continue;
            }

            frames.clear();
            values.clear();

            // Measured by where it is and where it looks.
            for (size_t k = begin; k < i; ++k) {
                frames.push_back(float(k));

                values.push_back(
                    {cameras_[k].target,
                     axisAngle({0, 0, 1}, rad(cameras_[k].yaw)) * axisAngle({1, 0, 0}, rad(cameras_[k].pitch)),
                     Vec3{1, 1, 1} *(cameras_[k].fov / 200)}
                );
            }

            for (size_t k : neededKeys(frames, values, 1.f, .008f)) {
                CameraKey cameraKey;
                cameraKey.frame = frames[k];
                cameraKey.camera = cameras_[begin + k];
                cameraKey.cut = begin > 0 && k == 0;
                cameraKey.straight = true;
                document.camera.push_back(cameraKey);
            }

            begin = i;
        }

        // Effects that were there before and after belong to the person, who still has them.
        for (auto& seen : effects_) {
            if ((seen.first && seen.open) || who(seen.who).empty()) {
                continue;
            }

            VfxEvent effect;
            effect.frame = seen.from;
            effect.duration = std::max(3.f, seen.to - seen.from);
            effect.bone = seen.bone;
            effect.source = seen.source;

            effect.actor = who(seen.who);
            effect.name = seen.name;
            document.vfx.push_back(effect);
        }

        for (auto [at, x] : placed_) {
            x.frame = at;
            document.vfx.push_back(x);
        }

        // Arrows and bolts of magic become props that fly along the same path.
        for (auto& flight : flights_) {
            if (flight.path.kept.empty()) {
                continue;
            }

            if (!flight.open && !flight.explosion.empty()) {
                VfxEvent effect;
                effect.frame = std::max(float(flight.path.kept.front().frame) + 1, std::floor(flight.to) + 1);
                effect.duration = 2 * kFps;
                effect.bone.clear();

                effect.source = SpotEffect{flight.explosion, {flight.now.translation, {}, {1, 1, 1}}}.source();
                effect.name = (flight.name.empty() ? "Projectile" : flight.name) + " bursts";
                document.vfx.push_back(effect);
            }

            if (isPlaceholder(flight.model)) {
                continue;   // a spell with nothing to see until it lands
            }

            flight.path.series(frames, values);
            Shape shape;
            shape.kind = ShapeKind::Model;
            shape.model = flight.model;
            shape.name = flight.name.empty() ? "Projectile" : flight.name;

            shape.base = values.front();
            const std::string base = shape.name;
            for (int n = 2; document.shapeIndex(shape.name) >= 0; ++n) {
                shape.name = base + " " + std::to_string(n);
            }

            Track track, look;
            track.target = shape.name;
            track.isShape = look.isShape = true;
            look.target = "look:" + shape.name;
            auto path = flight.path.everyFrame();

            // Measured from nowhere, so that no channel is left out: a prop has no rest to go back to.
            counts.keys += writeKeys(
                track,
                flight.path.kept.front().frame,
                path,
                {{1e6f, 0, 0}, {0, 0, 0, 0}, {-1, -1, -1}},
                .5f,
                .02f
            );

            auto& shown = look.curves[LookShown].keys;
            const float first = frames.front(), gone = std::max(first + 1, std::floor(flight.to) + 1);
            if (first > 0) {
                shown.push_back({0, 0, Interpolation::Constant});
            }

            shown.push_back({first, 1, Interpolation::Constant});
            if (!flight.open) {
                shown.push_back({gone, 0, Interpolation::Constant});
            }

            look.curves[LookShown].updateHandles();
            document.tracks.push_back(std::move(track));
            document.tracks.push_back(std::move(look));
            document.shapes.push_back(std::move(shape));
        }

        // Sounds. A voice and the subtitle that came with it are one line.
        std::vector<char> used(said_.size(), 0);
        std::map<uint64_t, std::string> stored;

        for (auto& heard : heard_) {
            const auto file = files.find(heard.file);
            if (file == files.end() || !file->second.bytes || file->second.bytes->empty()) {
                ++counts.unknownSounds;
                continue;
            }

            const std::string path = gamePath(file->second.path);
            SoundCue cue;
            cue.frame = heard.frame;
            cue.volume = heard.volume;
            cue.actor = who(heard.who);
            cue.lips = false;

            if (path.find("sound\\voice\\") != path.npos) {
                size_t best = said_.size();
                float off = 45;
                for (size_t i = 0; i < said_.size(); ++i) {
                    if (const float o = std::fabs(said_[i].frame - heard.frame); !used[i] && o < off) {
                        off = o;
                        best = i;
                    }
                }

                if (best < said_.size()) {
                    used[best] = 1;
                    cue.text = said_[best].text;
                    if (const auto n = who(said_[best].who); !n.empty()) {
                        cue.actor = n;
                    }
                }

                for (size_t i = 0; i < names.size(); ++i) {
                    if (!names[i].empty() && names[i] == cue.actor) {
                        cue.lips = !talks[i];   // the mouth was recorded with the face
                    }
                }
            }

            std::string& key = stored[heard.file];
            if (key.empty()) {
                const std::string base = path.substr(path.find_last_of('\\') + 1);
                key = base;
                for (int n = 2; document.soundFiles.count(key); ++n) {
                    key = std::to_string(n) + "_" + base;
                }

                document.soundFiles[key].bytes = file->second.bytes;
            }

            cue.file = key;
            document.sounds.push_back(std::move(cue));
            ++counts.sounds;
        }

        for (size_t i = 0; i < said_.size(); ++i) {
            if (used[i]) {
                continue;
            }

            SoundCue cue;
            cue.frame = said_[i].frame;
            cue.text = said_[i].text;
            cue.actor = who(said_[i].who);

            for (size_t p = 0; p < names.size(); ++p) {
                if (!names[p].empty() && names[p] == cue.actor) {
                    cue.lips = !talks[p];
                }
            }

            document.sounds.push_back(std::move(cue));
        }

        std::stable_sort(
            document.sounds.begin(),
            document.sounds.end(),
            [](auto& a, auto& b) {
                return a.frame < b.frame;
            }
        );

        std::stable_sort(document.vfx.begin(), document.vfx.end(), [](auto& a, auto& b) { return a.frame < b.frame; });

        if (hour_ >= 0) {
            Track track;
            track.target = "world:hour";
            track.isShape = true;
            const float until = hourNow_ + (hourNow_ < hour_ - 12 ? 24.f : 0.f);
            track.curves[0].keys = {{0, hour_, Interpolation::Linear}};

            if (until - hour_ > .25f) {   // less than that nobody sees, and one hour is easier to change than two
                track.curves[0].keys.push_back({float(document.end), until, Interpolation::Linear});
            }

            track.curves[0].updateHandles();
            document.tracks.push_back(std::move(track));
        }

        for (size_t i = 0; i < marks_.size(); ++i) {
            document.markers.push_back({std::round(marks_[i]), "Mark " + std::to_string(i + 1), MarkerKind::Note});
        }
        if (!weather_.empty()) {
            document.markers.push_back({0, weatherName_, MarkerKind::Weather, false, weather_});
        }

        document.sortMarkers();
        document.activate(document.cast.empty() ? -1 : 0);
        if (result) {
            *result = counts;
        }

        return document;
    }
}   // namespace bb
