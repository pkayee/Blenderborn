// Copies of the game's finished frame, taken from the back buffer after every effect has run, and before
// our interface is drawn over it. Whatever ENB, Community Shaders or a weather mod did is in the picture.
#pragma once
#include "pch.h"

#include <map>

#include "blenderborn/stage/host.h"

namespace bb {
    class Frames {
    public:
        bool store(int slot, const Projector& view);
        bool picture(int slot, Host::Picture& out) const;
        void drop(int slot);
        void clear();
        bool read(Image& out);   // false for formats we cannot convert, such as HDR
        static bool size(float& width, float& height);

    private:
        struct Slot {
            REX::W32::ID3D11Texture2D* texture = nullptr;
            REX::W32::ID3D11ShaderResourceView* view = nullptr;
            Projector camera;
            std::uint32_t width = 0, height = 0;
        };
        static void free(Slot& slot);
        std::map<int, Slot> slots_;
        REX::W32::ID3D11Texture2D* staging_ = nullptr;
        std::uint32_t stagingWidth_ = 0, stagingHeight_ = 0;
    };
}   // namespace bb
