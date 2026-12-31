#include "logo.h"

#include <algorithm>
#include <cmath>

#include "blenderborn/io/png.h"
#include "blenderborn/io/project.h"
#include "imgui_internal.h"

namespace bb {
    Logo::Logo(const std::string& file) {
        std::string b, error;
        if (!readFile(file, b, error) || !readPng(b, width_, height_, pixels_, error)) {
            width_ = height_ = 0;   // the name in plain text will do
        }
    }

    Logo::~Logo() {
        if (!ImGui::GetCurrentContext()) {
            return;
        }

        for (auto& [h, t] : sizes_) {
            ImGui::UnregisterUserTexture(t);
            ImGui::GetPlatformIO().Textures.find_erase(t);   // the list for the graphics backend, otherwise renewed only next frame
            IM_DELETE(t);
        }
    }

    void Logo::paint(ImDrawList* drawList, ImVec2 at, float height) {
        if (!*this) {
            return;
        }

        const int pixelHeight = std::clamp(int(std::lround(height)), 8, 1024),
                  w = std::max(1, int(std::lround(width(float(pixelHeight)))));
        auto*& texture = sizes_[pixelHeight];

        if (!texture) {
            // Shrunk to the exact size, averaging what each pixel covers. The graphics card would skip most of it.
            texture = IM_NEW(ImTextureData)();
            texture->Create(ImTextureFormat_RGBA32, w, pixelHeight);

            for (int y = 0; y < pixelHeight; ++y) {
                for (int x = 0; x < w; ++x) {
                    const int sourceLeft = x * width_ / w, sourceRight = std::max(sourceLeft + 1, (x + 1) * width_ / w),
                              sourceTop = y * height_ / pixelHeight,
                              y1 = std::max(
                        sourceTop + 1,
                        (y + 1) * height_ / pixelHeight
                              );

                    int sum[4] = {}, count = 0;
                    for (int v = sourceTop; v < y1; ++v) {
                        for (int u = sourceLeft; u < sourceRight; ++u, ++count) {
                            const uint8_t* p = &pixels_[(size_t(v) * size_t(width_) + size_t(u)) * 4];
                            for (int k = 0; k < 3; ++k) {
                                sum[k] += p[k] * p[3];
                            }
                            sum[3] += p[3];
                        }
                    }

                    auto* o = static_cast<unsigned char*>(texture->GetPixelsAt(x, y));
                    for (int k = 0; k < 3; ++k) {
                        o[k] = uint8_t(sum[3] ? sum[k] / sum[3] : 0);
                    }

                    o[3] = uint8_t(sum[3] / count);
                }
            }

            texture->UseColors = true;
            texture->SetStatus(ImTextureStatus_WantCreate);
            ImGui::RegisterUserTexture(texture);
        }

        at = {std::round(at.x), std::round(at.y)};   // sharp
        drawList->AddImage(texture->GetTexRef(), at, {at.x + float(w), at.y + float(pixelHeight)});
    }
}   // namespace bb
