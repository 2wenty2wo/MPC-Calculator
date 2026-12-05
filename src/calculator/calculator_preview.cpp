// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
#include "calculator/calculator_app.h"
#include "runtime/screen.h"
#include <cstring>
#include <filesystem>

namespace {
void capture(const std::filesystem::path& destination, const CalculatorView& view, const juce::Typeface::Ptr& face) {
    juce::Image image(juce::Image::ARGB, screen_width, screen_height, true);
    {
        juce::Graphics graphics(image);
        draw_calculator_page(graphics, face, view);
    }
    save_png(image, destination.string());
}
} // namespace

int write_calculator_preview(const std::string& png_path) {
    const auto face = calculator_typeface();
    CalculatorView view;
    view.expression = "1,250 + 375.5 =";
    view.result = "1,625.5";
    view.saved = "1,250";
    view.history_count = 4;
    view.history = {{{"500 × 2 =", "1,000"}, {"1,000 + 250 =", "1,250"},
                     {"1,250 + 375.5 =", "1,625.5"}, {"1,625.5 ÷ 5 =", "325.1"}}};
    const std::filesystem::path destination(png_path);
    auto variant = [&](const char* name) {
        return destination.parent_path() / (destination.stem().string() + name + ".png");
    };

    capture(destination, view, face);
    view.popup_title = "Loop";
    view.popup_body = "Loop off. Arithmetic must terminate.";
    capture(variant("-popup"), view, face);
    view.popup_title.clear();
    view.popup_body.clear();
    view.page = CalculatorPage::Shift;
    capture(variant("-shift"), view, face);
    view.page = CalculatorPage::History;
    view.history_index = 2;
    capture(variant("-history"), view, face);
    view.page = CalculatorPage::Error;
    view.expression = "1,625.5 ÷ 0 =";
    view.error = "Cannot divide by 0";
    view.decimals = 2;
    capture(variant("-error"), view, face);
    view.page = CalculatorPage::Settings;
    view.settings.layout = PadLayout::Calculator;
    capture(variant("-settings"), view, face);
    view.page = CalculatorPage::Power;
    capture(variant("-power"), view, face);
    CalculatorView scientific;
    scientific.scientific = true;
    scientific.mode = PadMode::Scientific;
    scientific.result = "0";
    capture(variant("-sci-empty"), scientific, face);
    scientific.expression = "sin( 30 )";
    scientific.result = "0.5";
    capture(variant("-sci"), scientific, face);
    scientific.page = CalculatorPage::Shift;
    capture(variant("-sci-shift"), scientific, face);
    // y = x × sin(x), traced right of centre.
    Graph graph;
    for (auto key : {Calculator::Key::VariableX, Calculator::Key::Mul, Calculator::Key::Sin,
                     Calculator::Key::VariableX, Calculator::Key::CloseParen})
        graph.press(key);
    CalculatorView plot;
    plot.page = CalculatorPage::Graph;
    plot.mode = PadMode::Graph;
    fill_graph_view(plot, graph, {}, -1);
    capture(variant("-graph-help"), plot, face);
    fill_graph_view(plot, graph, {}, 210);
    capture(variant("-graph"), plot, face);
    plot.page = CalculatorPage::Shift;
    capture(variant("-graph-shift"), plot, face);
    juce::Image splash(juce::Image::ARGB, screen_width, screen_height, true);
    {
        juce::Graphics graphics(splash);
        CalculatorApp app({}, true);
        app.draw(graphics);
    }
    save_png(splash, variant("-splash").string());
    return 0;
}

std::optional<int> run_calculator_tool(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "--preview-calc") == 0)
        return write_calculator_preview(argv[2]);
    return std::nullopt;
}
