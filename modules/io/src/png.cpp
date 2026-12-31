#include "blenderborn/io/png.h"

#include <cstdlib>

#include "ufbx.h"

namespace bb {
    bool readPng(
        const std::string& bytes,
        int& imageWidth,
        int& imageHeight,
        std::vector<uint8_t>& colors,
        std::string& error
    ) {
        auto byteAt = [&](size_t i) { return size_t(uint8_t(bytes[i])); };
        auto u32 = [&](size_t i) { return byteAt(i) << 24 | byteAt(i + 1) << 16 | byteAt(i + 2) << 8 | byteAt(i + 3); };
        if (bytes.size() < 33 || bytes.compare(0, 8, "\x89PNG\r\n\x1a\n") != 0 || bytes.compare(12, 4, "IHDR") != 0) {
            error = "Not a PNG picture.";
            return false;
        }

        const size_t width = u32(16), height = u32(20), type = byteAt(25);
        constexpr size_t kChannels[] = {1, 0, 3, 0, 2, 0, 4};   // for each type, 0 for those with a palette
        const size_t channels = (type < std::size(kChannels)) ? kChannels[type] : 0;

        if (!channels || byteAt(24) != 8 || byteAt(28) != 0) {
            error = "Save the PNG with 8 bits per channel, no palette and no interlacing.";
            return false;
        }

        if (!width || !height || width > 4096 || height > 4096) {
            error = "The picture is too large. Up to 4096 pixels wide and high works.";
            return false;
        }

        std::string packed;
        for (size_t at = 8; at + 12 <= bytes.size();) {
            const size_t length = u32(at);
            if (length > bytes.size() - at - 12) {
                break;
            }
            if (bytes.compare(at + 4, 4, "IDAT") == 0) {
                packed.append(bytes, at + 8, length);
            }

            at += length + 12;
        }

        const size_t line = width * channels;
        std::vector<uint8_t> raw((line + 1) * height);
        ufbx_inflate_input in{};
        in.total_size = in.data_size = packed.size();
        in.data = packed.data();
        ufbx_inflate_retain keep;
        keep.initialized = false;

        if (packed.empty() || ufbx_inflate(raw.data(), raw.size(), &in, &keep) != ptrdiff_t(raw.size())) {
            error = "The PNG is damaged.";
            return false;
        }

        colors.assign(width * height * 4, 255);
        for (size_t y = 0; y < height; ++y) {
            uint8_t* row = &raw[y * (line + 1) + 1];
            const uint8_t* above = y ? row - line - 1 : nullptr;

            const int filter = row[-1];
            for (size_t i = 0; i < line; ++i) {
                const int left = i >= channels ? row[i - channels] : 0, up = above ? above[i] : 0,
                          upLeft = above && i >= channels ? above[i - channels] : 0;
                int guess = 0;

                if (filter == 1) {
                    guess = left;
                } else if (filter == 2) {
                    guess = up;
                } else if (filter == 3) {
                    guess = (left + up) / 2;
                } else if (filter == 4) {
                    const int pa = std::abs(up - upLeft), pb = std::abs(left - upLeft),
                              pc = std::abs(left + up - 2 * upLeft);
                    guess = pa <= pb && pa <= pc ? left : pb <= pc ? up
                        : upLeft;
                }

                row[i] = uint8_t(row[i] + guess);
            }

            for (size_t x = 0; x < width; ++x) {
                const uint8_t* pixel = row + x * channels;
                uint8_t* o = &colors[(y * width + x) * 4];
                for (size_t k = 0; k < 3; ++k) {
                    o[k] = pixel[channels < 3 ? 0 : k];
                }
                if (channels == 2 || channels == 4) {
                    o[3] = pixel[channels - 1];
                }
            }
        }

        imageWidth = int(width);
        imageHeight = int(height);
        return true;
    }
}   // namespace bb
