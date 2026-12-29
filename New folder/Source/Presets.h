// Factory presets. "target" is the tonal balance per band (dB, relative) the plugin pulls the mix towards.
// These are style starting points set by judgement, not measurements of any band's recordings.
#pragma once
#include "Engine.h"

namespace ashgrave
{
struct Preset
{
    const char* group;
    const char* name;
    BandArray target;   // 60, 120, 400, 1.5k, 4k, 10k Hz
    float thresholdDb, ratio, attackMs, releaseMs, drive, satMix, width;
};

inline constexpr std::array<Preset, 8> kPresets {{
    { "METALCORE",   "Modern Metalcore",    {  0.0f, 1.0f, -3.0f, -3.0f, -4.0f, -10.0f }, -16.0f, 2.5f, 15.0f, 150.0f, 20.0f, 30.0f, 110.0f },
    { "METALCORE",   "Melodic Metalcore",   { -1.0f, 1.0f, -2.0f, -2.0f, -4.0f, -10.0f }, -15.0f, 2.0f, 20.0f, 180.0f, 15.0f, 30.0f, 115.0f },
    { "METALCORE",   "Djent / Progressive", {  1.0f, 1.0f, -4.0f, -2.0f, -4.0f, -11.0f }, -16.0f, 3.0f, 10.0f, 120.0f, 20.0f, 35.0f, 105.0f },
    { "METALCORE",   "Deathcore",           {  2.0f, 2.0f, -3.0f, -4.0f, -5.0f, -11.0f }, -18.0f, 3.0f, 10.0f, 120.0f, 30.0f, 40.0f, 105.0f },
    { "DEATH METAL", "Old School Death",    { -2.0f, 1.0f,  0.0f, -1.0f, -5.0f, -14.0f }, -14.0f, 2.0f, 25.0f, 200.0f, 35.0f, 40.0f,  95.0f },
    { "DEATH METAL", "Melodic Death",       { -1.0f, 1.0f, -1.0f, -1.0f, -4.0f, -11.0f }, -15.0f, 2.5f, 15.0f, 160.0f, 20.0f, 30.0f, 110.0f },
    { "DEATH METAL", "Technical Death",     { -1.0f, 0.0f, -2.0f, -1.0f, -3.0f, -10.0f }, -15.0f, 2.5f, 10.0f, 120.0f, 15.0f, 25.0f, 105.0f },
    { "DEATH METAL", "Brutal Death",        {  1.0f, 2.0f, -1.0f, -3.0f, -6.0f, -13.0f }, -18.0f, 3.5f, 10.0f, 130.0f, 35.0f, 45.0f, 100.0f },
}};
} // namespace ashgrave
