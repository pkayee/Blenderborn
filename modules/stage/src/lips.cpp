// Makes a mouth follow a line. The letters say which shapes come in which order, and the loudness of the
// recording says when: the mouth waits in pauses and hurries through quick words.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "blenderborn/stage/sound.h"

#include "blenderborn/core/text.h"

namespace bb {
    namespace {
        // The order of the mouth sliders in face.cpp, which is the game's.
        enum Mouth { Aah,
                     BigAah,
                     BMP,
                     ChJSh,
                     DST,
                     Eee,
                     Eh,
                     FV,
                     I,
                     K,
                     N,
                     Oh,
                     OohQ,
                     R,
                     Th,
                     W,
                     Shut = -1 };
        struct Sound {
            Mouth shape;
            float weight;
        };   // how much of the line's time it takes

        std::vector<Sound> soundsOf(const std::string& text) {
            std::vector<Sound> sounds;
            for (size_t i = 0; i < text.size(); ++i) {
                const char letter = lowered(text[i]),
                           next = i + 1 < text.size() ? lowered(text[i + 1]) : ' ';
                auto two = [&](const char* s) { return letter == s[0] && next == s[1]; };

                if (two("th")) {
                    sounds.push_back({Th, 1});
                    ++i;
                } else if (two("ch") || two("sh")) {
                    sounds.push_back({ChJSh, 1});
                    ++i;
                } else if (two("oo")) {
                    sounds.push_back({OohQ, 1.8f});
                    ++i;
                } else if (two("ee") || two("ea")) {
                    sounds.push_back({Eee, 1.8f});
                    ++i;
                } else if (two("ou") || two("ow")) {
                    sounds.push_back({BigAah, 1});
                    sounds.push_back({OohQ, .8f});
                    ++i;
                } else if (two("ai") || two("ay")) {
                    sounds.push_back({Eh, 1});
                    sounds.push_back({Eee, .8f});
                    ++i;
                } else if (letter == next && std::strchr("bcdfgklmnprst", letter)) {
                    continue;
                } else if (letter == 'e' && !std::isalpha((unsigned char)next) && i
                           && std::isalpha((unsigned char)text[i - 1]) && i > 1
                           && std::isalpha((unsigned char)text[i - 2])) {
                    continue;   // silent
                } else if (letter == 'a') {
                    sounds.push_back({Aah, 1.5f});
                } else if (letter == 'e') {
                    sounds.push_back({Eh, 1.2f});
                } else if (letter == 'i' || letter == 'y') {
                    sounds.push_back({I, 1.2f});
                } else if (letter == 'o') {
                    sounds.push_back({Oh, 1.5f});
                } else if (letter == 'u') {
                    sounds.push_back({OohQ, 1.2f});
                } else if (std::strchr("bmp", letter)) {
                    sounds.push_back({BMP, .9f});
                } else if (std::strchr("fv", letter)) {
                    sounds.push_back({FV, .9f});
                } else if (std::strchr("dstzx", letter)) {
                    sounds.push_back({DST, .7f});
                } else if (std::strchr("cgkh", letter)) {
                    sounds.push_back({K, .6f});
                } else if (std::strchr("ln", letter)) {
                    sounds.push_back({N, .7f});
                } else if (letter == 'r') {
                    sounds.push_back({R, .8f});
                } else if (std::strchr("wq", letter)) {
                    sounds.push_back({W, .9f});
                } else if (letter == 'j') {
                    sounds.push_back({ChJSh, .8f});
                } else if ((unsigned char)letter >= 0x80) {
                    if ((unsigned char)letter >= 0xC0) {
                        sounds.push_back({i % 2 ? Aah : Eh, 1.2f});
                    }
                }   // another alphabet: open and close
                else if (std::strchr(".,;:!?-", letter)) {
                    sounds.push_back({Shut, 1.6f});
                } else if (letter == ' ') {
                    sounds.push_back({Shut, .25f});
                }
            }

            return sounds;
        }
    }   // namespace

    void speak(const SoundCue& cue, const std::vector<uint8_t>* loudness, float time, float (& mouth)[kMouthShapes]) {
        const float length = cue.seconds();
        if (time < 0 || time > length) {
            return;
        }

        // How loud it is now, a little smoothed, and how much of the line's sound has already gone by.
        float open = .75f, gone = time / length;
        if (loudness && !loudness->empty()) {
            const float from = cue.skip * kLoudnessRate, at = from + time * kLoudnessRate,
                        to = from + length * kLoudnessRate;
            float sum = 0, before = 0, near = 0, weight = 0;

            for (size_t i = size_t(from); i < loudness->size() && float(i) <= to; ++i) {
                const float volume = float((*loudness)[i]) / 255, voiced = volume > .22f ? volume : 0;
                sum += voiced;
                if (float(i) + 1 <= at) {
                    before += voiced;
                } else if (float(i) < at) {
                    before += voiced * (at - float(i));
                }

                if (const float w = 1 - std::fabs(float(i) - at) / 3; w > 0) {
                    near += volume * w;
                    weight += w;
                }
            }

            open = weight > 0 ? clamp01((near / weight - .18f) * 1.5f) : 0;
            if (sum > 0) {
                gone = before / sum;
            }
        } else {
            open *= clamp01(time * 12) * clamp01((length - time) * 12);
        }

        if (open <= .01f) {
            return;
        }

        const auto line = soundsOf(cue.text);
        if (line.empty()) {   // no text: open and close with the voice
            const float turn = .5f + .5f * std::sin(time * 9);
            mouth[Aah] = std::max(mouth[Aah], open * (.4f + .4f * turn));

            mouth[Oh] = std::max(mouth[Oh], open * .5f * (1 - turn));
            return;
        }

        float total = 0, at = 0;
        for (auto& s : line) {
            total += s.weight;
        }

        const float now = gone * total;
        for (auto& sound : line) {
            // Each shape starts while the one before is still leaving, as mouths do.
            const float middle = at + sound.weight / 2, reach = sound.weight / 2 + .55f,
                   near = 1 - std::fabs(now - middle) / reach;
            at += sound.weight;
            if (sound.shape == Shut || near <= 0) {
                continue;
            }

            const bool closes = sound.shape == BMP || sound.shape == FV;   // lips press together however loud it is
            const float v = near * near * (3 - 2 * near) * (closes ? std::max(open, .8f) : open);
            mouth[sound.shape] = std::max(mouth[sound.shape], v);
        }
    }

    const SoundCue* lineAt(const Document& document, float frame) {
        const SoundCue* found = nullptr;
        for (auto& cue : document.sounds) {
            if (!cue.muted && !cue.text.empty() && frame >= cue.frame
                && frame < cue.frame + cue.seconds() * document.fps
                && (!found || cue.frame >= found->frame)) {
                found = &cue;
            }
        }

        return found;
    }
}   // namespace bb
