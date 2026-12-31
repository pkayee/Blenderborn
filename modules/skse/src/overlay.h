// Draws the editor over the game and routes input to it while it is open.
#pragma once
namespace bb::overlay {
    void install();   // call after kDataLoaded, when the swap chain exists
    void setOpen(bool on);
    void saveIsLoading();
    bool isOpen();
}   // namespace bb::overlay
