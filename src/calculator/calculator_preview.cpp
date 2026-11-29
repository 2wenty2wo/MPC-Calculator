// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
#include "calculator/calculator_app.h"
#include "runtime/screen.h"
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>

int write_calculator_preview(const std::string& png_path) {
    Calculator calc;
    // Mid-expression so both lines paint: 2 + 3 × 4, with memory set.
    calc.press(Calculator::Key::D2);
    calc.press(Calculator::Key::Add);
    calc.press(Calculator::Key::D3);
    calc.press(Calculator::Key::Mul);
    calc.press(Calculator::Key::D4);
    calc.press(Calculator::Key::MemPlus);

    CalculatorView view;
    std::snprintf(view.result, sizeof view.result, "%s", calc.result());
    std::snprintf(view.expression, sizeof view.expression, "%s", calc.expression());
    view.has_memory = calc.has_memory();
    view.viewing_tape = calc.viewing_tape();
    view.tape_index = calc.tape_index();
    view.tape_count = calc.tape_count();
    view.decimals = calc.decimals();
    view.error = calc.error();

    juce::Image image(juce::Image::ARGB, screen_width, screen_height, true);
    {
        juce::Graphics g(image);
        draw_calculator_page(g, load_typeface(), view);
    }
    save_png(image, png_path);
    return 0;
}

std::optional<int> run_calculator_tool(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "--preview-calc") == 0)
        return write_calculator_preview(argv[2]);
    return std::nullopt;
}
