// The mod's logo, read from logo.png in its folder, so it can be changed without building anything.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "imgui.h"

namespace bb {
    class Logo {
    public:
        explicit Logo(const std::string& file);
        ~Logo();
        Logo(const Logo&) = delete;
        Logo& operator=(const Logo&) = delete;
        explicit operator bool() const {
            return width_ > 0;
        }
        float width(float height) const {
            return height_ ? height * float(width_) / float(height_) : 0;
        }

        void paint(ImDrawList* drawList, ImVec2 at, float height);   // does nothing without a logo

    private:
        int width_ = 0, height_ = 0;
        std::vector<uint8_t> pixels_;
        std::map<int, ImTextureData*> sizes_;   // by height
    };
}   // namespace bb
