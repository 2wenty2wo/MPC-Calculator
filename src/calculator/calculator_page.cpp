// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
#include "calculator/calculator_app.h"
#include "runtime/screen.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
// Copied from demos/ui.h colours — apps must not include demos/.
const juce::Colour background {0xff10151b}, text {0xfff0f1eb}, muted {0xff98a7b5},
    mint {0xff8de0bd}, amber {0xfff0c674}, panel {0xff1b232b}, rule {0xff30404b},
    red {0xffff6b6b};

void label(juce::Graphics& g, juce::Typeface::Ptr font, const juce::String& value,
           int x, int y, int w, int h, float size, juce::Colour colour,
           juce::Justification justification = juce::Justification::centredLeft) {
    constexpr float smallest = 13;
    g.setColour(colour);
    g.setFont(juce::Font(juce::FontOptions(font).withHeight(std::max(size, smallest))));
    g.drawText(value, x, y, w, h, justification, false);
}

void soft_key(juce::Graphics& g, juce::Typeface::Ptr font, int index,
              const juce::String& title, const juce::String& value) {
    int x = 8 + index * 104;
    g.setColour(panel);
    g.fillRoundedRectangle(float(x), 6, 96, 38, 5);
    label(g, font, title, x + 10, 8, 82, 14, 10, muted);
    label(g, font, value, x + 10, 22, 82, 20, 17, text);
}

// Shrink a right-aligned result string until it fits `max_width` pixels.
float fit_height(juce::Typeface::Ptr font, const juce::String& value, int max_width, float want) {
    float h = want;
    while (h > 18) {
        juce::Font f(juce::FontOptions(font).withHeight(h));
        if (juce::GlyphArrangement::getStringWidth(f, value) <= max_width) return h;
        h -= 2;
    }
    return 18;
}
} // namespace

void draw_calculator_page(juce::Graphics& g, juce::Typeface::Ptr font, const CalculatorView& view) {
    g.fillAll(background);

    soft_key(g, font, 0, "MEM", "M+");
    soft_key(g, font, 1, "MEM", juce::String::fromUTF8("M−"));
    soft_key(g, font, 2, "MEM", "MR");

    label(g, font, "MPC CALC", 12, 52, 200, 18, 14, mint);
    if (view.has_memory)
        label(g, font, "M", 280, 52, 28, 18, 16, amber, juce::Justification::centredRight);

    juce::String expr = juce::String::fromUTF8(view.expression);
    label(g, font, expr.isEmpty() ? juce::String(" ") : expr, 12, 78, 296, 22, 16, muted,
          juce::Justification::centredRight);

    juce::String result = juce::String::fromUTF8(view.result);
    float height = fit_height(font, result, 296, 56);
    g.setColour(view.error ? red : text);
    g.setFont(juce::Font(juce::FontOptions(font).withHeight(height)));
    g.drawText(result, 12, 110, 296, 70, juce::Justification::centredRight, false);

    g.setColour(rule);
    g.fillRect(12, 205, 296, 1);

    char dec[24];
    if (view.decimals < 0) std::snprintf(dec, sizeof dec, "DEC FLOAT");
    else std::snprintf(dec, sizeof dec, "DEC %d", view.decimals);
    label(g, font, juce::String::fromUTF8(dec), 12, 210, 140, 20, 12, muted);

    if (view.viewing_tape && view.tape_count > 0) {
        char tape[32];
        std::snprintf(tape, sizeof tape, "TAPE %d/%d", view.tape_index + 1, view.tape_count);
        label(g, font, juce::String::fromUTF8(tape), 160, 210, 148, 20, 12, mint,
              juce::Justification::centredRight);
    } else {
        label(g, font, juce::String::fromUTF8("WHEEL tape · K1 dec"), 160, 210, 148, 20, 12, muted,
              juce::Justification::centredRight);
    }
}
