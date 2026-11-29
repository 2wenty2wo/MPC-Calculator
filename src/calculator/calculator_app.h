// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "runtime/app.h"

class CalculatorApp final : public App {
public:
    void render(const AudioBlock&, AudioBlock& output) override { output.fill(0); }

    void draw(juce::Graphics& graphics) override {
        graphics.fillAll(juce::Colour(0xff15181c));
        graphics.setColour(juce::Colours::white);
        graphics.setFont(28.0f);
        graphics.drawText("MPC Calculator", graphics.getClipBounds(), juce::Justification::centred);
    }
};
