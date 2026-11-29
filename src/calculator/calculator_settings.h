// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "calculator/calculator_controls.h"
#include <filesystem>

struct CalculatorSettings {
    PadLayout layout = PadLayout::Mpc;
    bool click = true;
    enum class Brightness { Dim, Normal, Bright } brightness = Brightness::Normal;
};

std::filesystem::path calculator_settings_path();
CalculatorSettings load_calculator_settings(const std::filesystem::path& path);
bool save_calculator_settings(const std::filesystem::path& path, const CalculatorSettings& settings);
