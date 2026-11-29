// SPDX-License-Identifier: AGPL-3.0-only
#include "calculator/calculator_app.h"
#include "calculator/offline.h"
#include "runtime/session.h"
#include "runtime/util.h"
#include <cstring>
#include <cstdint>
#include <fstream>
#include <iostream>

namespace {
void little(std::ofstream& file, uint32_t value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) file.put(char(value >> (8 * i)));
}
}

int calculator_self_test(const char* path) {
    Calculator model;
    using Key = Calculator::Key;
    for (auto key : {Key::D2, Key::Add, Key::D3, Key::Mul, Key::D4, Key::Equals}) model.press(key);
    require(!model.error() && std::strcmp(model.result(), "20") == 0, "Calculator engine self-test failed");

    Session session;
    CalculatorApp app;
    app.attach(session);
    SurfaceEvent press {};
    press.pad = 0;
    press.midi.status = 0x90;
    press.midi.value = 100;
    app.surface(press);
    AudioBlock input {}, output {};
    constexpr unsigned blocks = 5;
    constexpr unsigned frames = blocks * audio_frames;
    constexpr unsigned bytes_per_frame = audio_channels * sizeof(int16_t);
    constexpr unsigned bytes = frames * bytes_per_frame;
    std::ofstream file(path, std::ios::binary);
    require(bool(file), "Create test audio");
    file.write("RIFF", 4); little(file, 36 + bytes, 4); file.write("WAVEfmt ", 8);
    little(file, 16, 4); little(file, 1, 2); little(file, audio_channels, 2); little(file, audio_rate, 4);
    little(file, audio_rate * bytes_per_frame, 4); little(file, bytes_per_frame, 2); little(file, 16, 2);
    file.write("data", 4); little(file, bytes, 4);
    bool sounded = false;
    for (unsigned i = 0; i < blocks; ++i) {
        app.render(input, output);
        for (auto sample : output) {
            const auto pcm = uint16_t(sample >> 16);
            sounded |= pcm != 0;
            little(file, pcm, 2);
        }
    }
    file.close();
    require(bool(file), "Write test audio");
    require(sounded, "Calculator click self-test failed");
    std::cout << "SELF_TEST OK (standard arithmetic and click, " << frames << " stereo frames)\n";
    return 0;
}
