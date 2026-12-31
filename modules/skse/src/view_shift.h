// Shifts the game's picture by parts of a pixel, for films larger than the game.
//
// The game makes the matrices for each camera in one function, from the camera's view frustum. For the camera the player
// looks through, the frustum is moved during that call and put back after it. Everything that draws gets its matrices
// from there, shader mods included, so depth, normals and what they compute from them fit together. What must not move
// never sees it: which objects are in view, shadow maps, and other cameras.
//
// Not used: the shift the game has for TAA (State::projectionPosScaleX). Community Shaders and other upscalers set it
// for DLSS and FSR in every frame, and without TAA the game ignores it.
#pragma once
#include "pch.h"

namespace bb::view_shift {
    void install();   // when all plugins are loaded, so that theirs run inside of ours
    void set(float x, float y, float width, float height);   // in pixels to the right and down
    bool mixesFrames();   // TAA, DLSS or FSR was on in the last frame
}   // namespace bb::view_shift
