// The font bytes are generated at build time by cmake/EmbedFile.cmake, so there is no data file to lose.
#include "blenderborn/editor/font.h"

#include "imgui.h"

extern const unsigned char kFontData[];
extern const unsigned kFontSize;
void bb::loadFont() {
    ImFontConfig fontConfig;
    fontConfig.FontDataOwnedByAtlas = false;
    ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(kFontData), int(kFontSize), 14, &fontConfig);
}
