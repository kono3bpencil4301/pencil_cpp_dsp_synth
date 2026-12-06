#pragma once

#include "synth/synth_preset.h"

#include <filesystem>

SynthPreset LoadSynthPreset(const std::filesystem::path &path);
