#include "blenderborn/stage/sound.h"

#include "blenderborn/core/head.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>

#include "blenderborn/io/project.h"
#include "blenderborn/stage/video.h"
#include "blenderborn/core/text.h"
#include "miniaudio.h"

namespace bb {
    // ---------------------------------------------------------------- files
    bool isSoundFile(const std::string& name) {
        const std::string e = extensionOf(name);
        for (const char* x : {".wav", ".mp3", ".flac", ".ogg", ".xwm", ".fuz", ".m4a", ".aac", ".opus"}) {
            if (e == x) {
                return true;
            }
        }

        return false;
    }

    static bool decodeDirectly(const std::string& b, SoundClip& out) {
        ma_decoder_config maDecoderConfig = ma_decoder_config_init(ma_format_s16, 2, kSoundRate);
        ma_decoder maDecoder;
        if (ma_decoder_init_memory(b.data(), b.size(), &maDecoderConfig, &maDecoder) != MA_SUCCESS) {
            return false;
        }

        constexpr size_t kBlock = 48000, kMost = size_t(kSoundRate) * 60 * 60 * 2;   // an hour
        out.samples.clear();
        for (ma_uint64 got = 1; got && out.samples.size() < kMost;) {
            const size_t had = out.samples.size();
            out.samples.resize(had + kBlock * 2);
            got = 0;
            ma_decoder_read_pcm_frames(&maDecoder, out.samples.data() + had, kBlock, &got);
            out.samples.resize(had + size_t(got) * 2);
        }

        ma_decoder_uninit(&maDecoder);
        return !out.samples.empty();
    }

    static void measure(SoundClip& soundClip) {
        const size_t step = size_t(float(kSoundRate) / kLoudnessRate) * 2;
        std::vector<float> loudness;

        float most = 1;
        for (size_t i = 0; i < soundClip.samples.size(); i += step) {
            double sum = 0;
            const size_t n = std::min(step, soundClip.samples.size() - i);
            for (size_t k = 0; k < n; ++k) {
                sum += double(soundClip.samples[i + k]) * double(soundClip.samples[i + k]);
            }

            loudness.push_back(float(std::sqrt(sum / double(n))));
            most = std::max(most, loudness.back());
        }

        auto l = std::make_shared<std::vector<uint8_t>>();
        for (float r : loudness) {
            l->push_back(uint8_t(std::sqrt(r / most) * 255));
        }

        soundClip.loudness = l;
    }

    bool decodeSound(const std::string& bytes, SoundClip& out, std::string& error) {
        std::string data = bytes;
        if (data.size() > 12 && data.compare(0, 4, "FUZE") == 0) {   // Skyrim's voice files: a .lip, then an .xwm
            uint32_t lip = 0;
            std::memcpy(&lip, data.data() + 8, 4);
            if (lip > data.size() - 12) {
                error = "is damaged";
                return false;
            }

            data.erase(0, 12 + size_t(lip));
        }

        if (!decodeDirectly(data, out)) {
            if (!VideoWriter::available()) {
                error =
                    "needs ffmpeg to be read. Install the mod again, or put ffmpeg.exe in the game folder, or use WAV, MP3, OGG or FLAC";

                return false;
            }

            std::error_code problem;
            const std::string from = scratchFile(".in"), to = scratchFile(".wav");
            std::string wav;

            const bool ok = writeFile(
                from,
                data,
                error
                ) && runFfmpeg({"-i", from, "-vn", "-ar", "48000", "-ac", "2", to}) && readFile(
                to,
                wav,
                error
                ) && decodeDirectly(wav, out);

            std::filesystem::remove(toPath(from), problem);
            std::filesystem::remove(toPath(to), problem);
            if (!ok) {
                error = "is not a sound file that can be read";
                return false;
            }
        }

        error.clear();
        measure(out);
        return true;
    }

    SoundBank::~SoundBank() {
        {
            std::scoped_lock lock(lock_);
            stop_ = true;
        }

        if (worker_.joinable()) {
            worker_.join();
        }
    }

    SharedClip SoundBank::get(const std::string& name, const SoundFile& file) {
        if (!file.bytes) {
            return nullptr;
        }

        std::scoped_lock lock(lock_);
        auto [it, fresh] = entries_.try_emplace(file.bytes.get(), Entry{name, file.bytes, nullptr, false});
        if (fresh && !working_) {
            if (worker_.joinable()) {
                worker_.join();   // it has nothing left to do and is about to end
            }
            working_ = true;
            worker_ = std::thread([this] { work(); });
        }

        return it->second.clip;
    }

    void SoundBank::work() {
        for (;;) {
            std::shared_ptr<const std::string> bytes;
            std::string name, error;

            {
                std::scoped_lock lock(lock_);
                for (auto& e : entries_) {
                    if (!e.second.done) {
                        bytes = e.second.bytes;
                        name = e.second.name;
                        break;
                    }
                }

                if (!bytes || stop_) {
                    working_ = false;
                    return;
                }
            }

            auto clip = std::make_shared<SoundClip>();
            bool ok = false;
            try {
                ok = decodeSound(*bytes, *clip, error);
            } catch (...) {
                error = "is too large";
            }

            std::scoped_lock lock(lock_);
            auto it = entries_.find(bytes.get());
            it->second.done = true;

            if (ok) {
                it->second.clip = clip;
            } else {
                problems_.push_back(name + " " + error + ".");
            }
        }
    }

    bool SoundBank::loading() {
        std::scoped_lock lock(lock_);
        return working_;
    }

    std::string SoundBank::takeProblem() {
        std::scoped_lock lock(lock_);
        if (problems_.empty()) {
            return {};
        }

        std::string p = problems_.front();
        problems_.erase(problems_.begin());
        return p;
    }

    void SoundBank::forgetUnused() {
        std::scoped_lock lock(lock_);
        std::erase_if(entries_, [](auto& e) { return e.second.done && e.second.bytes.use_count() == 1; });
    }

    // ---------------------------------------------------------------- mixing
    static void hear(const Camera& camera, Vec3 from, float& left, float& right) {
        const Vec3 v = rotate(camera.rotation().conjugate(), from - camera.eye());
        const float far = std::max(length(v), 1.f), side = std::clamp(v.x / far, -1.f, 1.f) * .65f;

        // Film sound, not physics: a voice across the field is quieter but never lost.
        const float g = std::clamp(420.f / (far + 120.f), .35f, 1.f) * 1.41421f, a = (side + 1) * kPi / 4;
        left = g * std::cos(a);
        right = g * std::sin(a);
    }

    std::vector<SoundVoice> voicesAt(
        const Document& document,
        float frame,
        float ahead,
        const Camera& camera,
        const ClipOf& clip
    ) {
        std::vector<SoundVoice> out;
        const float now = frame / document.fps;

        std::map<std::string, Vec3> heads;
        for (auto& cue : document.sounds) {
            if (cue.muted) {
                continue;
            }

            const float from = cue.frame / document.fps;
            if (cue.file.empty() || from > now + ahead || from + cue.seconds() < now - .2f) {
                continue;
            }

            SoundVoice voice;
            voice.clip = clip(cue.file);
            if (!voice.clip) {
                continue;
            }

            voice.from = double(cue.frame) / double(document.fps);
            voice.skip = cue.skip;

            voice.length = cue.length > 0 ? cue.length : voice.clip->seconds() - cue.skip;
            voice.fadeIn = cue.fadeIn;
            voice.fadeOut = cue.fadeOut;

            if (auto* skeleton = cue.actor.empty() ? nullptr : document.actorSkeleton(cue.actor)) {
                auto it = heads.find(cue.actor);
                if (it == heads.end()) {
                    Pose pose = skeleton->toWorld(document.actorPose(cue.actor, frame));
                    const int h = headBone(*skeleton);
                    it = heads.emplace(
                        cue.actor,
                        pose.empty() ? Vec3{} : h >= 0 ? pose[size_t(h)].translation
                        : pose[0].translation + Vec3{0, 0, 110}
                    )
                        .first;
                }

                hear(camera, it->second, voice.left, voice.right);
            }

            voice.left *= cue.volume;
            voice.right *= cue.volume;
            out.push_back(std::move(voice));
        }

        return out;
    }

    void SoundMix::set(std::vector<SoundVoice> voices) {
        std::vector<Voice> next;
        for (auto& voice : voices) {
            float left = voice.left, right = voice.right;
            for (auto& playing : voices_) {
                if (playing.voice.clip == voice.clip && playing.voice.from == voice.from) {
                    left = playing.left;
                    right = playing.right;
                }
            }

            next.push_back({std::move(voice), left, right});
        }

        voices_ = std::move(next);
    }

    void SoundMix::add(double at, float* stereo, size_t frames) {
        const long long now = std::llround(at * kSoundRate);
        const float glide = 1.f / (.02f * kSoundRate);

        for (auto& voice : voices_) {
            const SoundVoice& settings = voice.voice;
            const long long from = std::llround(settings.from * kSoundRate),
                            skip = std::llround(double(settings.skip) * kSoundRate);
            const long long total = (long long)(settings.clip->samples.size() / 2),
                            length = std::min<long long>(
                std::llround(double(settings.length) * kSoundRate),
                total - skip
                            );

            const long long first = std::max(0LL, from - now), last = std::min<long long>(
                (long long)(frames),
                from + length - now
            );

            // A few thousandths of a second at either end, so a cut in the middle of a wave does not click.
            const float in = std::max(settings.fadeIn, .002f) * kSoundRate,
                        end = std::max(settings.fadeOut, .004f) * kSoundRate;
            for (long long i = first; i < last; ++i) {
                const long long time = now + i - from;
                const float gain = std::min({1.f, float(time) / in, float(length - time) / end}) / 32768.f;
                voice.left += std::clamp(settings.left - voice.left, -glide, glide);

                voice.right += std::clamp(
                    settings.right - voice.right,
                    -glide,
                    glide
                );

                const int16_t* int16T = &settings.clip->samples[size_t(time + skip) * 2];
                stereo[i * 2] += float(int16T[0]) * gain * voice.left;
                stereo[i * 2 + 1] += float(int16T[1]) * gain * voice.right;
            }
        }
    }

    void SoundMix::limit(float* stereo, size_t frames) {
        for (size_t i = 0; i < frames * 2; ++i) {
            if (const float a = std::fabs(stereo[i]); a > .8f) {
                stereo[i] = std::copysign(.8f + .2f * std::tanh((a - .8f) / .2f), stereo[i]);
            }
        }
    }

    std::vector<float> mixFilm(
        const Document& document,
        int start,
        int frames,
        const std::function<Camera(float)>& camera,
        const ClipOf& clip
    ) {
        auto at = [&](int i) { return size_t(std::llround(double(i) / double(document.fps) * kSoundRate)); };
        std::vector<float> out(at(frames) * 2, 0.f);

        SoundMix mix;
        for (int i = 0; i < frames; ++i) {
            const float f = float(start + i);
            mix.set(voicesAt(document, f, 1.5f / document.fps, camera(f), clip));
            mix.add(
                double(start) / double(document.fps) + double(at(i)) / kSoundRate,
                &out[at(i) * 2],
                at(i + 1) - at(i)
            );
        }

        SoundMix::limit(out.data(), out.size() / 2);
        return out;
    }

    bool writeWav(const std::string& path, const std::vector<float>& stereo, std::string& error) {
        std::string out;
        auto u32 = [&](uint32_t v) {
            for (int i = 0; i < 4; ++i) {
                out += char(v >> (8 * i));
            }
        };

        auto u16 = [&](uint32_t v) { out += char(v); out += char(v >> 8); };
        const uint32_t data = uint32_t(stereo.size() * 2);
        out += "RIFF";
        u32(36 + data);
        out += "WAVEfmt ";
        u32(16);
        u16(1);
        u16(2);
        u32(kSoundRate);
        u32(kSoundRate * 4);

        u16(4);
        u16(16);
        out += "data";
        u32(data);
        out.reserve(44 + data);

        for (float v : stereo) {
            u16(uint32_t(int(std::lround(std::clamp(v, -1.f, 1.f) * 32767.f))));
        }

        return writeFile(path, out, error);
    }

    // ---------------------------------------------------------------- the speakers
    void SoundPlayer::open() {
        if (tried_ || !speakers_) {
            return;
        }

        tried_ = true;
        ma_device_config maDeviceConfig = ma_device_config_init(ma_device_type_playback);
        maDeviceConfig.playback.format = ma_format_f32;
        maDeviceConfig.playback.channels = 2;
        maDeviceConfig.sampleRate = kSoundRate;
        maDeviceConfig.pUserData = this;

        maDeviceConfig.periodSizeInMilliseconds = 10;
        maDeviceConfig.dataCallback = [](ma_device* maDevice, void* out, const void*, ma_uint32 maUint32) {
            static_cast<SoundPlayer*>(maDevice->pUserData)->render(
                static_cast<float*>(out),
                maUint32
            );
        };

        auto* maDevice = new ma_device;
        if (ma_device_init(nullptr, &maDeviceConfig, maDevice) != MA_SUCCESS) {
            return delete maDevice;
        }

        if (ma_device_start(maDevice) != MA_SUCCESS) {
            ma_device_uninit(maDevice);
            return delete maDevice;
        }

        device_ = maDevice;
    }

    void SoundPlayer::close() {
        if (auto* maDevice = static_cast<ma_device*>(device_)) {
            ma_device_uninit(maDevice);
            delete maDevice;
        }

        device_ = nullptr;
        tried_ = false;
        running_ = false;
        gain_ = 0;
        soloEnd_ = 0;
    }

    void SoundPlayer::play(std::vector<SoundVoice> voices, double at) {
        if (!voices.empty()) {
            open();
        }

        std::scoped_lock lock(lock_);
        mix_.set(std::move(voices));
        if (!running_ || left_ >= 0 || std::fabs(at_ - at) > .08) {
            at_ = at;
        }

        running_ = true;
        left_ = -1;
    }

    void SoundPlayer::scrub(std::vector<SoundVoice> voices, double at) {
        if (!voices.empty()) {
            open();
        }

        std::scoped_lock lock(lock_);
        mix_.set(std::move(voices));
        at_ = at;
        running_ = true;
        left_ = kSoundRate / 12;
    }

    void SoundPlayer::stop() {
        std::scoped_lock lock(lock_);
        if (left_ < 0) {
            running_ = false;
        }
    }

    void SoundPlayer::listen(SharedClip clip, float skip) {
        if (clip) {
            open();
        }

        std::scoped_lock lock(lock_);
        soloAt_ = skip;
        soloEnd_ = clip ? double(clip->seconds()) : 0;
        solo_.set(clip ? std::vector<SoundVoice>{{clip, 0, 0, clip->seconds()}} : std::vector<SoundVoice>{});
    }

    bool SoundPlayer::listening() {
        std::scoped_lock lock(lock_);
        return soloAt_ < soloEnd_;
    }

    void SoundPlayer::render(float* stereo, size_t frames) {
        std::fill(stereo, stereo + frames * 2, 0.f);
        std::scoped_lock lock(lock_);

        if (running_ || gain_ > 0) {
            mix_.add(at_, stereo, frames);
            for (size_t i = 0; i < frames; ++i) {
                if (left_ >= 0 && left_-- == 0) {
                    running_ = false;
                }

                gain_ = clamp01(gain_ + (running_ ? 1.f : -1.f) / (.006f * kSoundRate));
                stereo[i * 2] *= gain_;
                stereo[i * 2 + 1] *= gain_;
            }

            at_ += double(frames) / kSoundRate;
            if (!running_) {
                left_ = -1;
            }
        }

        if (soloAt_ < soloEnd_) {
            solo_.add(soloAt_, stereo, frames);
            soloAt_ += double(frames) / kSoundRate;
        }

        SoundMix::limit(stereo, frames);
    }
}   // namespace bb
