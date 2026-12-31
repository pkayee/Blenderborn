#include "blenderborn/stage/film.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace bb {
    FilmPlan::FilmPlan(const FilmSettings& settings, const Document& document)
        : settings_(settings) {
        settings_.samples = std::clamp(settings.samples, 1, 128);
        settings_.shutter = std::clamp(settings.shutter, 0.f, 1.f);
        for (auto& cameraKey : document.camera) {
            if (cameraKey.cut) {
                cuts_.push_back(int(std::lround(cameraKey.frame)));
            }
        }

        frame_ = settings_.start;
        wait_ = settings_.warmup;
        hold_ = settings_.hold;
        pictures_ = settings_.samples;

        constexpr float kNoticeable = 1.01f;
        if (settings_.detailed && settings_.enlarge > kNoticeable) {
            constexpr int kMostAcross = 4;
            across_ = std::clamp(int(std::ceil(settings_.enlarge - .01f)), 2, kMostAcross);
            cells_ = across_ * across_;

            // With motion blur, each part of a pixel needs pictures from the whole time the shutter is open. Otherwise
            // things that move would look like a comb.
            constexpr int kFewest = 4;
            pictures_ = settings_.samples == 1 ? cells_
                : (std::max(settings_.samples, cells_ * kFewest) + cells_ - 1) / cells_ * cells_;
            probing_ = 1;
        }
    }

    void FilmPlan::shiftWorks(bool yes) {
        if (!yes) {
            cells_ = across_ = 1;
            pictures_ = settings_.samples;
            // The frames that were for each shift now help the picture itself.
            settings_.hold = hold_ = std::max(settings_.hold, settings_.settle);
        }
    }

    void FilmPlan::shiftOf(int picture, Step& step) const {
        if (cells_ == 1) {
            return;
        }

        // One part of the pixel after another, but not in rows.
        const int stride = cells_ == 4 ? 3 : cells_ == 9 ? 4 : 7;
        const int cell = picture % cells_ * stride % cells_, round = picture / cells_;

        // Later rounds land elsewhere within each part, which smooths edges.
        const auto within = [&](float step) {
            const float at = float(round) * step + .5f;
            return at - std::floor(at) - .5f;
        };

        const auto across = float(across_);
        step.shiftX = (float(cell % across_) + .5f + within(.7549f)) / across - .5f;
        step.shiftY = (float(cell / across_) + .5f + within(.5698f)) / across - .5f;
    }

    bool FilmPlan::next(Step& out) {
        if (frame_ > settings_.end) {
            return false;
        }

        out = {};
        out.index = frame_ - settings_.start;

        // The exposure is centered on the frame, so blur does not shift the timing.
        const bool blurs = settings_.samples > 1;
        const float offset =
            blurs ? ((float(sample_) + .5f) / float(pictures_) - .5f) * settings_.shutter : 0;
        out.frame = float(frame_) + offset;

        if (wait_ > 0) {
            // Warming up at the first frame lets particles start; after a cut only the camera has to settle.
            out.seconds = frame_ == settings_.start ? 1 / settings_.fps : 0;
            --wait_;
            return true;
        }

        const int settle = settings_.settle;
        if (probing_) {
            // The same moment twice, the second time from beside.
            out.shiftX = probing_ == 2 ? kProbeX : 0;
            out.shiftY = probing_ == 2 ? kProbeY : 0;
            if (++settling_ >= settle) {
                out.probe = probing_;
                settling_ = -1;
                probing_ = probing_ == 1 ? 2 : 0;
            }

            return true;
        }

        shiftOf(sample_, out);

        // How far the world moves before this picture. All of a frame's pictures together make one frame.
        const float seconds = !blurs ? (sample_ == 0 ? 1 / settings_.fps : 0) : sample_ == 0
            ? (1 - settings_.shutter * float(pictures_ - 1) / float(pictures_)) / settings_.fps
            : settings_.shutter / float(pictures_) / settings_.fps;

        // It moves first and then waits, so that fire and hair have the time to become clear too.
        out.seconds = std::exchange(moved_, true) ? 0 : seconds;
        if (sample_ == 0 && hold_ > 0) {
            --hold_;
            return true;
        }

        if (cells_ > 1 && settle > 0 && ++settling_ < settle) {
            return true;
        }

        settling_ = -1;
        moved_ = false;
        out.grab = true;

        if (++sample_ == pictures_) {
            out.last = true;
            sample_ = 0;
            ++frame_;
            hold_ = settings_.hold;

            if (std::find(cuts_.begin(), cuts_.end(), frame_) != cuts_.end()) {
                wait_ = settings_.cutSettle;
            }
        }

        return true;
    }

    Quat viewTurn(float shiftX, float shiftY, float scale) {
        if (scale <= 0 || (shiftX == 0 && shiftY == 0)) {
            return {};
        }
        const float yaw = std::atan2(shiftX, scale), pitch = std::atan2(shiftY, std::hypot(scale, shiftX));
        return axisAngle({0, 1, 0}, -yaw) * axisAngle({1, 0, 0}, -pitch);
    }

    float evenTurns(int width, float scale) {
        const float side = scale > 0 ? float(width) / 2 / scale : 0;
        return 1 / (1 + side * side / 3);
    }

    Image middleOf(const Image& image) {
        Image middle(image.width / 2, image.height / 2);
        for (int row = 0; row < middle.height; ++row) {
            const uint8_t* const from = image.at(image.width / 4, image.height / 4 + row);
            std::copy(from, from + size_t(middle.width) * 4, middle.at(0, row));
        }

        return middle;
    }

    void Accumulator::setSize(int width, int height, bool weave) {
        outWidth_ = width;
        outHeight_ = height;
        weave_ = weave && width > 0 && height > 0;
        count_ = 0;
        sum_ = {};
        woven_ = {};
    }

    void Accumulator::add(const Image& image, float shiftX, float shiftY, float scale) {
        if (count_ == 0 || image.width != width_ || image.height != height_) {
            width_ = image.width;
            height_ = image.height;
            count_ = 0;

            if (weave_) {
                woven_.assign(size_t(outWidth_) * size_t(outHeight_) * 4, 0);
            } else {
                sum_.assign(image.pixels.size(), 0);
            }
        }

        ++count_;
        if (!weave_) {
            for (size_t i = 0; i < sum_.size(); ++i) {
                sum_[i] += image.pixels[i];
            }
            return;
        }

        const float largerX = float(outWidth_) / float(width_), largerY = float(outHeight_) / float(height_);
        const float middleX = float(width_) / 2, middleY = float(height_) / 2;
        const Quat back = viewTurn(shiftX, shiftY, scale).conjugate();

        const Vec3 right = rotate(back, {1, 0, 0}), down = rotate(back, {0, -1, 0}), ahead = rotate(back, {0, 0, -1});
        for (int row = 0; row < outHeight_; ++row) {
            const float fromMiddleY = (float(row) + .5f) / largerY - middleY;
            float* target = &woven_[size_t(row) * size_t(outWidth_) * 4];

            const Vec3 rowStart = ahead * scale + down * fromMiddleY;
            for (int column = 0; column < outWidth_; ++column, target += 4) {
                const float fromMiddleX = (float(column) + .5f) / largerX - middleX;

                // Where this pixel of the film is in the picture.
                float atX = fromMiddleX - shiftX, atY = fromMiddleY - shiftY;
                if (scale > 0) {
                    const Vec3 seen = rowStart + right * fromMiddleX;
                    atX = seen.x * scale / -seen.z;
                    atY = -seen.y * scale / -seen.z;
                }

                atX += middleX - .5f;
                atY += middleY - .5f;

                const auto firstX = int(std::floor(atX)), firstY = int(std::floor(atY));
                for (int y = firstY; y <= firstY + 1; ++y) {
                    for (int x = firstX; x <= firstX + 1; ++x) {
                        // As far as the next pixel of the film, and never nothing, so that there are no holes.
                        constexpr float kLeast = 1e-4f;
                        const float weight = std::max(1 - std::fabs(atX - float(x)) * largerX, kLeast)
                            * std::max(1 - std::fabs(atY - float(y)) * largerY, kLeast);
                        const uint8_t* source = image.at(std::clamp(x, 0, width_ - 1), std::clamp(y, 0, height_ - 1));
                        target[0] += weight * float(source[0]);
                        target[1] += weight * float(source[1]);
                        target[2] += weight * float(source[2]);
                        target[3] += weight;
                    }
                }
            }
        }
    }

    Image Accumulator::take() {
        const auto count = uint32_t(std::max(1, count_));
        count_ = 0;

        if (weave_) {
            Image image(outWidth_, outHeight_);
            for (size_t i = 0; i < image.pixels.size(); i += 4) {
                const float weight = std::max(woven_[i + 3], 1e-12f);
                for (size_t channel = 0; channel < 3; ++channel) {
                    image.pixels[i + channel] =
                        uint8_t(std::clamp(woven_[i + channel] / weight + .5f, 0.f, 255.f));
                }

                image.pixels[i + 3] = 255;
            }

            return image;
        }

        Image image(width_, height_);
        for (size_t i = 0; i < sum_.size(); ++i) {
            image.pixels[i] = uint8_t((sum_[i] + count / 2) / count);
        }
        if (outWidth_ > 0 && outHeight_ > 0 && (outWidth_ != width_ || outHeight_ != height_)) {
            return resized(image, outWidth_, outHeight_);
        }

        return image;
    }

    // ---------------------------------------------------------------- another size
    namespace {
        // For each pixel along one side of the result: the first one it is made of, and how much each counts. Lanczos,
        // which keeps edges sharp.
        struct Blend {
            int first = 0;
            std::vector<float> weights;
        };

        std::vector<Blend> blends(int from, int to) {
            constexpr float kReach = 3;
            const float ratio = float(from) / float(to), wide = std::max(ratio, 1.f);
            const auto wave = [](float x) {
                return std::fabs(x) < 1e-5f ? 1 : std::sin(kPi * x) / (kPi * x);
            };

            std::vector<Blend> all(size_t(std::max(to, 0)));
            for (int i = 0; i < to; ++i) {
                const float at = (float(i) + .5f) * ratio - .5f;
                const auto first = int(std::ceil(at - kReach * wide)), last = int(std::floor(at + kReach * wide));
                Blend& blend = all[size_t(i)];
                blend.first = first;

                float sum = 0;
                for (int k = first; k <= last; ++k) {
                    const float away = (float(k) - at) / wide;
                    const float weight = std::fabs(away) < kReach ? wave(away) * wave(away / kReach) : 0;
                    blend.weights.push_back(weight);
                    sum += weight;
                }

                for (float& weight : blend.weights) {
                    weight /= sum;
                }
            }

            return all;
        }
    }   // namespace

    Image resized(const Image& image, int width, int height) {
        const auto columns = blends(image.width, width), rows = blends(image.height, height);
        const size_t line = size_t(width) * 3;

        std::vector<float> wide(line * size_t(image.height));   // as wide as the result, as high as the original
        for (int y = 0; y < image.height; ++y) {
            float* target = &wide[line * size_t(y)];
            for (auto& blend : columns) {
                for (size_t k = 0; k < blend.weights.size(); ++k) {
                    const uint8_t* source = image.at(std::clamp(blend.first + int(k), 0, image.width - 1), y);
                    target[0] += blend.weights[k] * float(source[0]);
                    target[1] += blend.weights[k] * float(source[1]);
                    target[2] += blend.weights[k] * float(source[2]);
                }

                target += 3;
            }
        }

        Image result(width, height);
        std::vector<float> sum(line);

        for (int y = 0; y < height; ++y) {
            const Blend& blend = rows[size_t(y)];
            std::fill(sum.begin(), sum.end(), 0.f);
            for (size_t k = 0; k < blend.weights.size(); ++k) {
                const auto from = size_t(std::clamp(blend.first + int(k), 0, image.height - 1));
                const float* source = &wide[line * from];
                for (size_t i = 0; i < line; ++i) {
                    sum[i] += blend.weights[k] * source[i];
                }
            }

            uint8_t* target = result.at(0, y);
            for (size_t x = 0; x < size_t(width); ++x) {
                for (size_t channel = 0; channel < 3; ++channel) {
                    target[x * 4 + channel] = uint8_t(std::clamp(sum[x * 3 + channel] + .5f, 0.f, 255.f));
                }
                target[x * 4 + 3] = 255;
            }
        }

        return result;
    }

    // ---------------------------------------------------------------- has it moved?
    bool measureShift(const Image& before, const Image& after, float& x, float& y) {
        constexpr int kFarthest = 5, kRim = kFarthest + 3;
        if (before.width != after.width || before.height != after.height || before.width < 4 * kRim
            || before.height < 4 * kRim) {
            return false;
        }

        const auto light = [](const Image& image, int column, int row) {
            const uint8_t* pixel = image.at(column, row);
            return float(pixel[0]) * .3f + float(pixel[1]) * .6f + float(pixel[2]) * .1f;
        };

        // Whole pixels first, by trying.
        const int step = std::max(1, before.width / 400);
        float best = 1e30f;

        int bestX = 0, bestY = 0;
        for (int moveY = -kFarthest; moveY <= kFarthest; ++moveY) {
            for (int moveX = -kFarthest; moveX <= kFarthest; ++moveX) {
                float sum = 0;
                for (int row = kRim; row < before.height - kRim && sum < best; row += step) {
                    for (int column = kRim; column < before.width - kRim; column += step) {
                        const float off = light(after, column, row) - light(before, column + moveX, row + moveY);
                        sum += std::min(off * off, 900.f);   // a flame should not decide it
                    }
                }

                if (sum < best) {
                    best = sum;
                    bestX = moveX;
                    bestY = moveY;
                }
            }
        }

        // Then the rest, from how the light changes around each pixel.
        double slopesXX = 0, slopesXY = 0, slopesYY = 0, changeX = 0, changeY = 0;
        double count = 0;

        for (int row = kRim; row < before.height - kRim; row += step) {
            for (int column = kRim; column < before.width - kRim; column += step) {
                const int fromX = column + bestX, fromY = row + bestY;
                const float off = light(after, column, row) - light(before, fromX, fromY);
                if (std::fabs(off) > 30) {
                    continue;
                }

                const double slopeX = double(light(before, fromX + 1, fromY) - light(before, fromX - 1, fromY)) / 2;
                const double slopeY = double(light(before, fromX, fromY + 1) - light(before, fromX, fromY - 1)) / 2;
                slopesXX += slopeX * slopeX;
                slopesXY += slopeX * slopeY;
                slopesYY += slopeY * slopeY;
                changeX += slopeX * double(off);
                changeY += slopeY * double(off);
                ++count;
            }
        }

        const double area = slopesXX * slopesYY - slopesXY * slopesXY;
        constexpr double kFlat = .05;   // less than this on average is a wall in the dark
        if (count < 100 || slopesXX < kFlat * count || slopesYY < kFlat * count || area < 1e-3 * slopesXX * slopesYY) {
            return false;
        }

        x = float(bestX) + float(std::clamp((slopesYY * changeX - slopesXY * changeY) / area, -1., 1.));
        y = float(bestY) + float(std::clamp((slopesXX * changeY - slopesXY * changeX) / area, -1., 1.));
        return true;
    }
}   // namespace bb
