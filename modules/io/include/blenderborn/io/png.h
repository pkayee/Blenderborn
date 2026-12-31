// Reads pictures the interface shows, such as the logo.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bb {
    // RGBA, top row first. Takes 8-bit gray and color PNGs, with or without transparency, that are not interlaced.
    bool readPng(const std::string& bytes, int& width, int& height, std::vector<uint8_t>& colors, std::string& error);
}   // namespace bb
