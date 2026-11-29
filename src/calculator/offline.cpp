// SPDX-License-Identifier: AGPL-3.0-only
#include "calculator/calculator_app.h"
#include "calculator/offline.h"
#include "runtime/screen.h"
#include "runtime/util.h"
#include <cstdint>
#include <fstream>
#include <iostream>

namespace {
void little(std::ofstream& file, uint32_t value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) file.put(char(value >> (8 * i)));
}
}

int calculator_self_test(const char* path) {
    CalculatorApp app;
    AudioBlock input {}, output {};
    constexpr unsigned bytes_per_frame = audio_channels * sizeof(int16_t);
    constexpr unsigned bytes_per_block = audio_frames * bytes_per_frame;
    std::ofstream file(path, std::ios::binary);
    require(bool(file), "Create test audio");
    file.write("RIFF", 4); little(file, 36 + bytes_per_block, 4); file.write("WAVEfmt ", 8);
    little(file, 16, 4); little(file, 1, 2); little(file, audio_channels, 2); little(file, audio_rate, 4);
    little(file, audio_rate * bytes_per_frame, 4); little(file, bytes_per_frame, 2); little(file, 16, 2);
    file.write("data", 4); little(file, bytes_per_block, 4);
    app.render(input, output);
    for (auto sample : output) little(file, uint16_t(sample >> 16), 2);
    file.close();
    require(bool(file), "Write test audio");
    std::cout << "SELF_TEST OK (" << audio_frames << " stereo frames)\n";
    return 0;
}

int calculator_preview(const char* path) {
    CalculatorApp app;
    juce::Image image(juce::Image::ARGB, screen_width, screen_height, true);
    juce::Graphics graphics(image);
    app.draw(graphics);
    save_png(image, path);
    return 0;
}
