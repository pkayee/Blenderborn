#include "frames.h"

#include "engine.h"

namespace bb {
    namespace d3d = REX::W32;
    namespace {
        struct BackBuffer {
            d3d::ID3D11Texture2D* texture = nullptr;
            d3d::D3D11_TEXTURE2D_DESC description{};
            BackBuffer() {
                auto* data = engine::renderer();
                auto* chain = data ? data->renderWindows[0].swapChain : nullptr;

                if (chain && chain->GetBuffer(
                    0,
                    d3d::IID_ID3D11Texture2D,
                    reinterpret_cast<void**>(&texture)
                    ) >= 0 && texture) {
                    texture->GetDesc(&description);
                } else {
                    texture = nullptr;
                }
            }

            ~BackBuffer() {
                if (texture) {
                    texture->Release();
                }
            }

            BackBuffer(const BackBuffer&) = delete;
        };
        auto* device() {
            return engine::renderer()->forwarder;
        }

        auto* context() {
            return engine::renderer()->context;
        }

        void copy(d3d::ID3D11Texture2D* to, const BackBuffer& from) {
            if (from.description.sampleDesc.count > 1) {
                context()->ResolveSubresource(to, 0, from.texture, 0, from.description.format);
            } else {
                context()->CopyResource(to, from.texture);
            }
        }
    }   // namespace

    void Frames::free(Slot& slot) {
        if (slot.view) {
            slot.view->Release();
        }
        if (slot.texture) {
            slot.texture->Release();
        }

        slot = {};
    }

    bool Frames::size(float& width, float& height) {
        BackBuffer buffer;
        if (!buffer.texture) {
            return false;
        }

        width = float(buffer.description.width);
        height = float(buffer.description.height);
        return true;
    }

    bool Frames::store(int slot, const Projector& view) {
        BackBuffer buffer;
        if (!buffer.texture) {
            return false;
        }

        Slot& stored = slots_[slot];
        if (!stored.texture || stored.width != buffer.description.width
            || stored.height != buffer.description.height) {
            free(stored);
            auto wanted = buffer.description;
            wanted.mipLevels = wanted.arraySize = 1;
            wanted.sampleDesc = {1, 0};
            wanted.usage = d3d::D3D11_USAGE_DEFAULT;
            wanted.bindFlags = d3d::D3D11_BIND_SHADER_RESOURCE;
            wanted.cpuAccessFlags = 0;
            wanted.miscFlags = 0;

            if (device()->CreateTexture2D(
                &wanted,
                nullptr,
                &stored.texture
                ) < 0 || device()->CreateShaderResourceView(
                    stored.texture,
                    nullptr,
                    &stored.view
                ) < 0) {
                free(stored);
                return false;
            }

            stored.width = wanted.width;
            stored.height = wanted.height;
        }

        copy(stored.texture, buffer);
        stored.camera = view;
        return true;
    }

    bool Frames::picture(int slot, Host::Picture& out) const {
        auto i = slots_.find(slot);
        if (i == slots_.end() || !i->second.view) {
            return false;
        }

        out.texture = reinterpret_cast<std::uint64_t>(i->second.view);
        out.view = i->second.camera;
        return true;
    }

    void Frames::drop(int slot) {
        if (auto i = slots_.find(slot); i != slots_.end()) {
            free(i->second);
            slots_.erase(i);
        }
    }

    void Frames::clear() {
        for (auto& s : slots_) {
            free(s.second);
        }

        slots_.clear();
        if (staging_) {
            staging_->Release();
            staging_ = nullptr;
        }
    }

    bool Frames::read(Image& out) {
        BackBuffer buffer;
        if (!buffer.texture) {
            return false;
        }

        const bool colors = buffer.description.format == d3d::DXGI_FORMAT_R8G8B8A8_UNORM
            || buffer.description.format == d3d::DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        const bool isBgra = buffer.description.format == d3d::DXGI_FORMAT_B8G8R8A8_UNORM,
                   ten = buffer.description.format == d3d::DXGI_FORMAT_R10G10B10A2_UNORM;
        if (!colors && !isBgra && !ten) {
            return false;
        }

        if (!staging_ || stagingWidth_ != buffer.description.width || stagingHeight_ != buffer.description.height) {
            if (staging_) {
                staging_->Release();
                staging_ = nullptr;
            }

            auto wanted = buffer.description;
            wanted.mipLevels = wanted.arraySize = 1;
            wanted.sampleDesc = {1, 0};
            wanted.usage = d3d::D3D11_USAGE_STAGING;
            wanted.bindFlags = 0;
            wanted.cpuAccessFlags = d3d::D3D11_CPU_ACCESS_READ;
            wanted.miscFlags = 0;

            if (device()->CreateTexture2D(&wanted, nullptr, &staging_) < 0) {
                return false;
            }

            stagingWidth_ = wanted.width;
            stagingHeight_ = wanted.height;
        }

        copy(staging_, buffer);
        d3d::D3D11_MAPPED_SUBRESOURCE map{};
        if (context()->Map(staging_, 0, d3d::D3D11_MAP_READ, 0, &map) < 0) {
            return false;
        }

        const int w = int(stagingWidth_), h = int(stagingHeight_);
        if (out.width != w || out.height != h) {
            out = Image(w, h);
        }

        for (int y = 0; y < h; ++y) {
            const auto* source = static_cast<const std::uint8_t*>(map.data) + std::size_t(y) * map.rowPitch;
            std::uint8_t* target = out.at(0, y);

            for (int x = 0; x < w; ++x, source += 4, target += 4) {
                if (ten) {
                    std::uint32_t v;
                    std::memcpy(&v, source, 4);
                    target[0] = std::uint8_t(v >> 2);
                    target[1] = std::uint8_t(v >> 12);
                    target[2] = std::uint8_t(v >> 22);
                } else {
                    target[0] = source[isBgra ? 2 : 0];
                    target[1] = source[1];
                    target[2] = source[isBgra ? 0 : 2];
                }

                target[3] = 255;
            }
        }

        context()->Unmap(staging_, 0);
        return true;
    }
}   // namespace bb
