// 8-bit RGBA images, plus a writer for stills.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bb {
    struct Image {
        int width = 0, height = 0;
        std::vector<uint8_t> pixels;   // RGBA, top row first
        Image() = default;
        Image(int newWidth, int newHeight)
            : width(newWidth)
            , height(newHeight)
            , pixels(size_t(newWidth) * size_t(newHeight) * 4) {}

        uint8_t* at(int x, int y) {
            return &pixels[(size_t(y) * size_t(width) + size_t(x)) * 4];
        }

        const uint8_t* at(int x, int y) const {
            return &pixels[(size_t(y) * size_t(width) + size_t(x)) * 4];
        }
    };
    bool writePng(const std::string& path, const Image& image, std::string& error);
}   // namespace bb
