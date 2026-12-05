// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
#include "calculator/calculator_app.h"
#include "runtime/screen.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

extern "C" {
extern const unsigned char calculator_font_start[] __attribute__((weak));
extern const unsigned char calculator_font_end[] __attribute__((weak));
}

juce::Typeface::Ptr calculator_typeface() {
    const auto start = reinterpret_cast<uintptr_t>(calculator_font_start);
    const auto end = reinterpret_cast<uintptr_t>(calculator_font_end);
    if (start && end > start) {
        if (auto face = juce::Typeface::createSystemTypefaceFor(calculator_font_start, end - start)) return face;
    }
    return load_typeface();
}

namespace {
using Page = CalculatorPage;
using K = Calculator::Key;
const juce::Colour black {0xff000000}, white {0xffffffff}, yellow {0xffffbb00}, blue {0xff36b2ff},
    crimson {0xffe2134b}, charcoal {0xff2e2e33}, interior {0xff1b1b1e}, amber {0xff8d6700},
    track {0xff45454d}, border {0xff5e5e66}, grey {0xff787880},
    error_fill {0xff3a0513}, orange {0xffff8000}, mpc_orange {0xffff8a00},
    // Shift LED rgb(0.3, 0.85, 1.0) → pad half fill / "Shift held" title.
    shift_cyan {0xff4dd9ff}, popup_outline {0xffc8c8c8},
    // Scientific mode title.
    violet {0xffb070ff};

void label(juce::Graphics& g, const juce::Typeface::Ptr& face, const std::string& value,
           int x, int y, int w, int h, float size, juce::Colour colour,
           juce::Justification alignment = juce::Justification::centredLeft, float minimum = 0.0f) {
    if (value.empty()) return;
    const auto text = juce::String::fromUTF8(value.c_str());
    auto font = juce::Font(juce::FontOptions(face).withHeight(size));
    while (minimum > 0 && size > minimum && juce::GlyphArrangement::getStringWidth(font, text) > w) {
        size -= 1;
        font.setHeight(size);
    }
    g.setColour(colour);
    g.setFont(font);
    g.drawText(text, x, y, w, h, alignment, true);
}

void box(juce::Graphics& g, int x, int y, int w, int h, juce::Colour fill, juce::Colour outline) {
    g.setColour(fill);
    g.fillRect(x, y, w, h);
    g.setColour(outline);
    g.drawRect(x, y, w, h);
}

void soft_key(juce::Graphics& g, const juce::Typeface::Ptr& face, int index, const char* value,
              juce::Colour outline, bool filled = false) {
    const int x = 10 + index * 107;
    box(g, x, 10, 86, 26, filled ? white : black, outline);
    label(g, face, value, x + 2, 10, 82, 26, 14, filled ? black : outline, juce::Justification::centred);
}

// The font has no superscript y or x, so x^y, e^x, 10^x and the inverse trig −1 draw a smaller, raised exponent.
void key_label(juce::Graphics& g, const juce::Typeface::Ptr& face, K key, int x, int y, int w, int h,
               float size, juce::Colour colour, float minimum = 0.0f) {
    const char* base = key == K::Power ? "x" : key == K::ExpE ? "e" : key == K::TenPower ? "10"
                     : key == K::ASin ? "sin" : key == K::ACos ? "cos" : key == K::ATan ? "tan" : nullptr;
    if (!base) {
        label(g, face, calculator_key_label(key), x, y, w, h, size, colour, juce::Justification::centred, minimum);
        return;
    }
    const char* power = key == K::Power ? "y" : key == K::ExpE || key == K::TenPower ? "x" : "−1";
    const float small = size * 0.7f;
    const auto width = [&](const char* text, float height) {
        return int(std::ceil(juce::GlyphArrangement::getStringWidth(
            juce::Font(juce::FontOptions(face).withHeight(height)), text)));
    };
    const int base_w = width(base, size), power_w = width(power, small);
    const int left = x + (w - base_w - power_w) / 2;
    label(g, face, base, left, y, base_w + 1, h, size, colour);
    label(g, face, power, left + base_w, y - int(size * 0.3f), power_w + 1, h, small, colour);
}

void pad_grid(juce::Graphics& g, const juce::Typeface::Ptr& face, PadLayout layout, bool shift, int y,
              int row_h = 22, int box_h = 19, float font = 16, PadMode mode = PadMode::Standard,
              bool second = false) {
    constexpr int pad_w = 70;
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            const unsigned pad = unsigned((3 - row) * 4 + column);
            const auto key = mode_pad_key(layout, pad, mode);
            const auto shown = shift ? shifted_pad_key(layout, pad, mode, second) : key;
            const bool modified = shown != key;
            const bool accent = key >= K::Equals;
            const auto normal_fill = key == K::Equals || key == K::VariableX ? orange : accent ? yellow : interior;
            const auto normal_ink = accent ? black : white;
            const auto normal_outline = accent ? normal_fill : track;
            const int x = 14 + column * 74;
            const int top = y + row * row_h;
            if (modified) {
                // 50/50 split: left = unshifted look, right = shift LED cyan, 1 px divider.
                const int half = pad_w / 2;
                g.setColour(normal_fill);
                g.fillRect(x, top, half, box_h);
                g.setColour(shift_cyan);
                g.fillRect(x + half, top, pad_w - half, box_h);
                g.setColour(black);
                g.fillRect(x + half - 1, top, 1, box_h);
                g.setColour(normal_outline);
                g.drawRect(x, top, pad_w, box_h);
                // Glyphs stay inside their half (leave the divider pixel clear).
                key_label(g, face, key, x + 1, top, half - 2, box_h, 16, normal_ink);
                key_label(g, face, shown, x + half + 1, top, pad_w - half - 2, box_h, 16, black);
            } else {
                const auto ink = accent ? black : shift ? grey : white;
                box(g, x, top, pad_w, box_h, normal_fill, normal_outline);
                key_label(g, face, shown, x + 2, top, pad_w - 4, box_h, font, ink, 9);
            }
        }
    }
}

void focus(juce::Graphics& g, int x, int w) {
    g.setColour(white);
    g.fillRect(x, 202, w, 1);
    g.fillRect(x, 202, 1, 15);
    g.fillRect(x + w - 1, 202, 1, 15);
}

// The bracket over one footer slot marks the knob last used (K1, K2 or K3). Never more than one slot.
void focus_slot(juce::Graphics& g, int slot) {
    if (slot == 0) focus(g, 4, 108);
    else if (slot == 1) focus(g, 116, 100);
    else focus(g, 220, 96);
}

std::string history_label(const CalculatorView& view) {
    if (view.page == Page::History)
        return "History " + std::to_string(view.history_index + 1) + " of " + std::to_string(view.history_count);
    return "History: " + std::to_string(view.history_count);
}

void footer(juce::Graphics& g, const juce::Typeface::Ptr& face, const CalculatorView& view) {
    const bool history = view.page == Page::History;
    const bool angle = view.scientific && !history; // Scientific: K3 sets DEG or RAD.
    focus_slot(g, history ? 1 : view.main_knob == 2 && !angle ? 0 : view.main_knob);
    const auto decimals = view.decimals < 0 ? "Auto" : std::to_string(view.decimals);
    label(g, face, "Decimals: " + decimals, 12, 203, 99, 21, 11, white);
    label(g, face, history_label(view), 124, 203, 91, 21, 11, history ? blue : white, juce::Justification::centredLeft, 9);
    if (history)
        label(g, face, "Push to reuse", 228, 203, 86, 21, 12, white);
    if (angle) {
        label(g, face, view.radians ? "Angle: RAD" : "Angle: DEG", 228, 203, 83, 21, 11, white);
        for (int half = 0; half < 2; ++half) {
            g.setColour(half == int(view.radians) ? white : track);
            g.fillRect(228 + half * 40, 230, 36, 4);
        }
    }
    for (int step = 0; step < 8; ++step) {
        g.setColour(step == view.decimals + 1 ? white : track);
        g.fillRect(12 + step * 10, 230, 8, 4);
    }
    g.setColour(track);
    g.fillRect(124, 230, 80, 4);
    if (view.history_count) {
        const int pos = history ? 74 * view.history_index / std::max(1, view.history_count - 1) : 74;
        g.setColour(history ? blue : white);
        g.fillRect(124 + pos, 230, 6, 4);
    }
    g.setColour(view.page == Page::Shift ? crimson : white);
    juce::Path arrow;
    arrow.addTriangle(309, 234, 313, 230, 317, 234);
    g.fillPath(arrow);
    g.fillRect(312, 234, 2, 3);
}

void menu_header(juce::Graphics& g, const juce::Typeface::Ptr& face, const char* title) {
    label(g, face, "<  Back", 13, 10, 100, 24, 14, white);
    label(g, face, title, 210, 10, 96, 24, 14, grey, juce::Justification::centredRight);
}

void settings_page(juce::Graphics& g, const juce::Typeface::Ptr& face, const CalculatorView& view) {
    menu_header(g, face, "Settings");
    const char* layout = view.settings.layout == PadLayout::Mpc ? "MPC" : "Calculator";
    constexpr const char* levels[] = {"Dim", "Normal", "Bright"};
    const char* names[] = {"Pad layout", "Click sound", "Pad brightness"};
    const char* values[] = {layout, view.settings.click ? "On" : "Off", levels[int(view.settings.brightness)]};
    for (int row = 0; row < 3; ++row) {
        const int y = 38 + row * 24;
        const bool selected = row == view.settings_row;
        if (selected) {
            g.setColour(charcoal);
            g.fillRect(6, y, 308, 22);
        }
        g.setColour(white);
        if (row == 0) {
            for (int i = 0; i < 4; ++i) g.drawRect(16 + (i % 2) * 8, y + 3 + (i / 2) * 8, 6, 6);
        } else if (row == 1) {
            g.drawRect(16, y + 8, 4, 6);
            g.drawLine(20, y + 8, 25, y + 4);
            g.drawLine(25, y + 4, 25, y + 18);
            g.drawLine(25, y + 18, 20, y + 14);
            g.drawVerticalLine(29, float(y + 7), float(y + 15));
        } else {
            g.drawRect(19, y + 6, 10, 10);
            g.drawVerticalLine(24, float(y + 2), float(y + 4));
            g.drawVerticalLine(24, float(y + 18), float(y + 20));
        }
        label(g, face, names[row], 52, y, 137, 22, 13, white);
        label(g, face, values[row], 195, y, 111, 22, 13, selected ? blue : white,
              juce::Justification::centredRight);
    }
    label(g, face, std::string(layout) + " pads", 14, 112, 150, 16, 12, yellow);
    label(g, face, "K1–K3 or −/+ to change", 140, 112, 166, 16, 11, grey, juce::Justification::centredRight);
    pad_grid(g, face, view.settings.layout, false, 130, 27, 24, 16);
}

void power_page(juce::Graphics& g, const juce::Typeface::Ptr& face, const CalculatorView& view) {
    menu_header(g, face, "Power");
    const char* actions[] = {"Exit", "Turn off", "Cancel"};
    for (int row = 0; row < 3; ++row) {
        const int y = 64 + row * 36;
        const bool selected = row == view.power_row;
        if (selected) {
            g.setColour(charcoal);
            g.fillRect(24, y, 273, 31);
        }
        g.setColour(row == 1 ? crimson : white);
        if (row == 0) {
            g.drawRect(46, y + 8, 10, 15);
            g.drawArrow({41.0f, float(y + 15), 53.0f, float(y + 15)}, 1.0f, 5.0f, 6.0f);
        } else if (row == 1) {
            g.drawEllipse(44.0f, float(y + 10), 13.0f, 13.0f, 1.0f);
            g.setColour(selected ? charcoal : black);
            g.fillRect(48, y + 8, 5, 7);
            g.setColour(crimson);
            g.drawVerticalLine(50, float(y + 7), float(y + 16));
        } else {
            g.drawLine(46, y + 11, 55, y + 20, 1.5f);
            g.drawLine(55, y + 11, 46, y + 20, 1.5f);
        }
        label(g, face, actions[row], 76, y, 198, 31, 15, selected ? blue : white);
    }
    label(g, face, "Turn wheel to choose · Push to select", 16, 202, 288, 25, 12, grey,
          juce::Justification::centred, 10);
}

void history_page(juce::Graphics& g, const juce::Typeface::Ptr& face, const CalculatorView& view) {
    for (int row = 0; row < int(view.history.size()) && row + view.history_first < view.history_count; ++row) {
        const int y = 80 + row * 27;
        const bool selected = view.history_first + row == view.history_index;
        if (selected) {
            g.setColour(charcoal);
            g.fillRect(6, y, 299, 26);
        }
        const auto& item = view.history[row];
        label(g, face, item.expression, 14, y, 171, 26, 13, selected ? white : grey,
              juce::Justification::centredLeft, 9);
        label(g, face, item.result, 187, y, 111, 26, 14, selected ? blue : white,
              juce::Justification::centredRight, 9);
    }
    if (view.history_count) {
        g.setColour(track);
        g.fillRect(311, 80, 4, 108);
        g.setColour(blue);
        g.fillRect(311, 80 + view.history_index * 96 / std::max(1, view.history_count - 1), 4, 12);
    }
}
// K1–K3 sit under the three footer slots, as on every other page: label above, knob position below.
void graph_footer(juce::Graphics& g, const juce::Typeface::Ptr& face, const CalculatorView& view) {
    const auto& window = view.graph.window;
    char text[3][32];
    std::snprintf(text[0], sizeof text[0], "Zoom: ±%.3g", window.half_x);
    std::snprintf(text[1], sizeof text[1], "Move x: %.3g", window.x_center);
    std::snprintf(text[2], sizeof text[2], "Move y: %.3g", window.y_center);
    focus_slot(g, view.graph.knob);
    for (int knob = 0; knob < 3; ++knob) {
        const int x = knob == 0 ? 12 : knob == 1 ? 124 : 228;
        // The table follows K1 (its step) but not the pan knobs.
        const auto ink = view.graph.table && knob ? grey : white;
        label(g, face, text[knob], x, 203, knob == 2 ? 83 : 99, 21, 11, ink, juce::Justification::centredLeft, 9);
        g.setColour(track);
        g.fillRect(x, 230, 80, 4);
        g.setColour(ink);
        g.fillRect(x + std::clamp(view.graph.knobs[size_t(knob)], 0, 127) * 74 / 127, 230, 6, 4);
    }
}

const juce::Colour curve_colour[2] {orange, blue};
const char* const curve_name[2] {"y1", "y2"};

void graph_table(juce::Graphics& g, const juce::Typeface::Ptr& face, const CalculatorView& view) {
    constexpr int left = graph_left, top = graph_top, w = graph_columns, row_h = 16;
    constexpr int col_w = w / 3;
    box(g, left - 1, top - 1, w + 2, graph_rows + 2, black, track);
    g.setColour(charcoal);
    g.fillRect(left, top, w, row_h);
    label(g, face, "x", left + 6, top, col_w - 12, row_h, 12, white, juce::Justification::centredRight);
    for (int curve = 0; curve < 2; ++curve)
        label(g, face, curve_name[curve], left + (curve + 1) * col_w + 6, top, col_w - 12, row_h, 12,
              curve_colour[curve], juce::Justification::centredRight);
    for (int row = 0; row < int(view.graph_table.size()); ++row) {
        const int y = top + row_h + 2 + row * row_h;
        for (int column = 0; column < 3; ++column)
            label(g, face, view.graph_table[size_t(row)][size_t(column)], left + column * col_w + 6, y, col_w - 12,
                  row_h, 13, column == 0 ? grey : white, juce::Justification::centredRight, 9);
    }
    g.setColour(track);
    for (int column = 1; column < 3; ++column) g.drawVerticalLine(left + column * col_w, float(top), float(top + graph_rows));
}

// Stock page shape: soft keys on top, the current y = formula, the plot or table, knob slots underneath.
void graph_page(juce::Graphics& g, const juce::Typeface::Ptr& face, const CalculatorView& view) {
    const auto& screen = view.graph;
    const int current = screen.curve;
    const bool tracing = screen.trace_column >= 0;
    // The Trace button steps Trace, Zero, Min, Max, y1=y2, then off; lit while a trace is on.
    constexpr const char* finds[] = {"Trace", "Zero", "Min", "Max", "y1=y2"};
    soft_key(g, face, 0, tracing ? finds[int(screen.find)] : "Trace", screen.table ? border : white,
             tracing && !screen.table);
    soft_key(g, face, 1, current ? "Curve y2" : "Curve y1", curve_colour[current]);
    soft_key(g, face, 2, screen.table ? "Graph" : "Table", white);
    label(g, face, std::string(curve_name[current]) + " =", 13, 40, 40, 24, 16, curve_colour[current]);
    const auto& formula = view.graph_formula[size_t(current)];
    const int formula_w = view.second ? 218 : 252; // Room for the 2nd marker while it is latched.
    if (view.second) label(g, face, "2nd", 278, 40, 30, 24, 14, shift_cyan, juce::Justification::centredRight);
    if (formula.empty())
        label(g, face, "x is the orange pad · Shift: sin cos ( )", 56, 40, formula_w, 24, 13, popup_outline,
              juce::Justification::centredLeft, 9);
    else
        label(g, face, formula, 56, 40, formula_w, 24, 16, view.graph_valid[size_t(current)] ? yellow : grey,
              juce::Justification::centredLeft, 9);
    if (screen.table) {
        graph_table(g, face, view);
        graph_footer(g, face, view);
        return;
    }

    constexpr int left = graph_left, top = graph_top, w = graph_columns, h = graph_rows;
    const auto& window = screen.window;
    const double half_y = window.half_x * h / w;
    const auto px = [&](double x) { return left + (x - window.x_center + window.half_x) / (2 * window.half_x) * (w - 1); };
    const auto py = [&](double y) { return top + (h - 1) * (0.5 - (y - window.y_center) / (2 * half_y)); };
    box(g, left - 1, top - 1, w + 2, h + 2, black, track);
    g.saveState();
    g.reduceClipRegion(left, top, w, h);
    g.setColour(border);
    g.drawHorizontalLine(int(std::lround(py(0))), float(left), float(left + w));
    g.drawVerticalLine(int(std::lround(px(0))), float(top), float(top + h));
    // The other curve first, so the one being edited and traced draws on top.
    for (const int curve : {1 - current, current}) {
        // A gap (NaN) or a jump taller than the screen (tan, 1/x) lifts the pen.
        juce::Path path;
        bool down = false;
        float last = 0;
        const auto& ys = view.graph_y[size_t(curve)];
        for (int column = 0; column < int(ys.size()); ++column) {
            const float y = ys[size_t(column)];
            if (std::isnan(y)) { down = false; continue; }
            const float sy = float(std::clamp(py(y), double(top - h), double(top + 2 * h)));
            if (down && std::abs(sy - last) < h) path.lineTo(float(left + column), sy);
            else path.startNewSubPath(float(left + column), sy);
            down = true;
            last = sy;
        }
        g.setColour(curve_colour[curve]);
        g.strokePath(path, juce::PathStrokeType(1.5f));
    }
    const auto& ys = view.graph_y[size_t(current)];
    if (tracing && screen.trace_column < int(ys.size())) {
        const float x = float(left + screen.trace_column);
        g.setColour(shift_cyan);
        g.drawVerticalLine(int(x), float(top), float(top + h));
        const double y = view.trace_y;
        if (std::isfinite(y)) {
            g.setColour(white);
            g.fillEllipse(x - 3, float(py(y)) - 3, 6, 6);
        }
    }
    g.restoreState();
    if (!formula.empty() && !view.graph_valid[size_t(current)])
        label(g, face, "Finish the formula", left, top, w, h, 14, grey, juce::Justification::centred);

    if (tracing) {
        // Sized to the text, inside the frame, on the side away from the trace so the dot stays visible.
        const int text_w = std::min(w - 8, int(std::ceil(juce::GlyphArrangement::getStringWidth(
            juce::Font(juce::FontOptions(face).withHeight(12)), juce::String::fromUTF8(view.trace_text.c_str())))));
        const int badge_w = text_w + 6;
        const int badge_x = screen.trace_column > w / 2 ? left : left + w - badge_w;
        g.setColour(black);
        g.fillRect(badge_x, top, badge_w, 15);
        label(g, face, view.trace_text, badge_x + 3, top, text_w + 1, 15, 12, shift_cyan,
              juce::Justification::centredLeft, 9);
    }
    graph_footer(g, face, view);
}

void popup(juce::Graphics& g, const juce::Typeface::Ptr& face, const CalculatorView& view);
} // namespace

void draw_calculator_page(juce::Graphics& g, juce::Typeface::Ptr face, const CalculatorView& view) {
    g.fillAll(black);
    if (view.page == Page::Settings) { settings_page(g, face, view); return; }
    if (view.page == Page::Power) { power_page(g, face, view); return; }
    if (view.page == Page::Graph) {
        graph_page(g, face, view);
        popup(g, face, view);
        return;
    }

    const bool shift = view.page == Page::Shift;
    const bool error = view.page == Page::Error;
    const bool graph = view.mode == PadMode::Graph;
    if (graph) {
        soft_key(g, face, 0, "Settings", white);
        soft_key(g, face, 1, "Reset view", white);
        soft_key(g, face, 2, view.graph.curve ? "Clear y2" : "Clear y1",
                 view.graph_formula[size_t(view.graph.curve)].empty() ? border : crimson);
    } else {
        soft_key(g, face, 0, shift ? "Settings" : "Save +", error ? border : white);
        soft_key(g, face, 1, "Save −", error ? border : white);
        soft_key(g, face, 2, shift ? "Forget" : "Recall", shift ? crimson : view.saved.empty() || error ? border : white,
                 !shift && !error && !view.saved.empty());
    }
    std::string title = shift && graph ? "Shift · Graph · Erase = AC"
        : shift && view.scientific
        ? (view.radians ? (view.saved.empty() ? "Shift · RAD · Erase = AC" : "Shift · RAD")
                        : (view.saved.empty() ? "Shift · DEG · Erase = AC" : "Shift · DEG"))
        : shift ? (view.saved.empty() ? "Shift held · Erase = AC" : "Shift · Erase = AC")
        : view.page == Page::History ? history_label(view)
        : view.scientific ? (view.radians ? "Scientific · RAD" : "Scientific · DEG") : "Calculator";
    if (view.second && view.mode != PadMode::Standard && view.page != Page::History) {
        if (!shift) title += " · 2nd";
        else title = graph || view.saved.empty() ? "Shift · 2nd · Erase = AC" : "Shift · 2nd";
    }
    const int title_w = shift && (graph || view.saved.empty()) ? 294 : 174;
    label(g, face, title, 13, 50, title_w, 20, 16,
          shift ? shift_cyan : view.scientific && view.page != Page::History ? violet : yellow);
    if (!view.saved.empty() && !graph)
        label(g, face, "Saved: " + view.saved, 174, 50, 132, 20, 13, shift || error ? grey : white,
              juce::Justification::centredRight, 9);

    if (view.page == Page::History) {
        history_page(g, face, view);
    } else if (shift) {
        g.setColour(charcoal);
        g.fillRect(14, 76, 292, 27);
        if (graph) {
            label(g, face, std::string(view.graph.curve ? "y2 = " : "y1 = ") + view.graph_formula[size_t(view.graph.curve)], 21, 76, 278,
                  27, 13, view.graph.curve ? blue : yellow, juce::Justification::centredLeft, 9);
        } else {
            label(g, face, view.expression, 21, 76, 163, 27, 13, yellow, juce::Justification::centredLeft, 9);
            label(g, face, view.result, 188, 76, 110, 27, 18, white, juce::Justification::centredRight, 9);
        }
        pad_grid(g, face, view.settings.layout, true, 107, 22, 19, 16, view.mode, view.second);
    } else {
        box(g, 14, 82, 292, 33, interior, error ? crimson : amber);
        label(g, face, view.expression, 23, 82, 274, 33, 15, yellow, juce::Justification::centredRight, 10);
        if (view.scientific && view.expression.empty() && !error)
            label(g, face, "Hold Shift: sin cos tan log π ( )", 23, 82, 274, 33, 13, popup_outline,
                  juce::Justification::centredLeft, 9);
        box(g, 14, 117, 292, 74, error ? error_fill : charcoal, error ? crimson : amber);
        if (error) {
            label(g, face, view.error, 23, 123, 274, 42, 23, crimson, juce::Justification::centredRight, 12);
            label(g, face, "Press any key to clear", 23, 166, 274, 18, 12, white);
        } else {
            label(g, face, view.result, 23, 117, 274, 74, 46, white, juce::Justification::centredRight, 18);
        }
    }
    if (graph) graph_footer(g, face, view);
    else footer(g, face, view);
    popup(g, face, view);
}

namespace {
void popup(juce::Graphics& g, const juce::Typeface::Ptr& face, const CalculatorView& view) {
    if (!view.popup_title.empty()) {
        g.setColour(juce::Colour(0x80000000));
        g.fillRect(0, 0, screen_width, screen_height);
        constexpr int box_w = 268, pad = 14, title_h = 18, line_h = 18;
        auto font = juce::Font(juce::FontOptions(face).withHeight(14));
        const auto body = juce::String::fromUTF8(view.popup_body.c_str());
        juce::String line1 = body, line2;
        if (juce::GlyphArrangement::getStringWidth(font, body) > box_w - 2 * pad) {
            const int split = int(view.popup_body.size() / 2);
            int at = split;
            while (at > 0 && view.popup_body[size_t(at)] != ' ') --at;
            if (at <= 0) {
                at = split;
                while (at < int(view.popup_body.size()) && view.popup_body[size_t(at)] != ' ') ++at;
            }
            if (at > 0 && at < int(view.popup_body.size())) {
                line1 = juce::String::fromUTF8(view.popup_body.substr(0, size_t(at)).c_str());
                line2 = juce::String::fromUTF8(view.popup_body.substr(size_t(at) + 1).c_str());
            }
        }
        const int body_h = line2.isEmpty() ? line_h : line_h * 2 + 2;
        const int box_h = pad + title_h + 6 + body_h + pad;
        const int box_x = (screen_width - box_w) / 2, box_y = (screen_height - box_h) / 2;
        g.setColour(black);
        g.fillRect(box_x, box_y, box_w, box_h);
        g.setColour(popup_outline);
        g.drawRect(box_x, box_y, box_w, box_h, 1);
        label(g, face, view.popup_title, box_x + pad, box_y + pad, box_w - 2 * pad, title_h, 14, white,
              juce::Justification::centred);
        label(g, face, line1.toStdString(), box_x + pad, box_y + pad + title_h + 6, box_w - 2 * pad, line_h, 14,
              mpc_orange, juce::Justification::centred, 9);
        if (line2.isNotEmpty())
            label(g, face, line2.toStdString(), box_x + pad, box_y + pad + title_h + 6 + line_h + 2,
                  box_w - 2 * pad, line_h, 14, mpc_orange, juce::Justification::centred, 9);
    }
}
} // namespace
