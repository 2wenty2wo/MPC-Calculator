// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
#pragma once
#include "calculator/calculator.h"
#include "runtime/app.h"
#include <atomic>
#include <mutex>
#include <optional>
#include <string>

// Desk calculator on the MPC Sample pads and soft keys. The model sits behind
// a mutex taken on the MIDI and screen threads only — never in render().
class CalculatorApp : public App {
public:
    void render(const AudioBlock& input, AudioBlock& output) override;
    void surface(const SurfaceEvent& event) override;
    void lights(SurfaceLights& lights, Clock::time_point now) override;
    void draw(juce::Graphics& g) override;

private:
    void handle_pad(unsigned pad, bool down);
    void handle_button(SurfaceButton button, bool pressed);
    void handle_control(const SurfaceInput& input);
    void click();

    Calculator calc;
    std::mutex calc_lock;
    std::atomic<bool> shift_held {false};

    std::atomic<unsigned> clicks {0}; // MIDI posts; audio consumes.
    unsigned click_remaining = 0;    // Audio thread only.
    juce::Typeface::Ptr font;
};

// Screen thread / preview: one paint of the calculator UI from a snapshot.
struct CalculatorView {
    char result[64] {};
    char expression[64] {};
    bool has_memory = false;
    bool viewing_tape = false;
    int tape_index = -1;
    int tape_count = 0;
    int decimals = -1; // -1 FLOAT, 0..6
    bool error = false;
};

void draw_calculator_page(juce::Graphics& g, juce::Typeface::Ptr font, const CalculatorView& view);

// One-shot: --preview-calc out.png
int write_calculator_preview(const std::string& png_path);
std::optional<int> run_calculator_tool(int argc, char** argv);
