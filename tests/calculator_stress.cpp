// SPDX-License-Identifier: AGPL-3.0-only
#include "calculator/calculator_app.h"
#include "runtime/screen.h"
#include "runtime/session.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

namespace {
using Key = Calculator::Key;
using Button = SurfaceButton;
using Control = SurfaceControl;
using Page = CalculatorPage;
using namespace std::chrono_literals;
constexpr unsigned fuzz_steps = 750;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void button(CalculatorApp& app, Button key, bool pressed = true) {
    SurfaceEvent event {};
    event.input = {SurfaceInput::Kind::Button, uint8_t(key), pressed};
    app.surface(event);
}

void control(CalculatorApp& app, Control key, int delta, uint8_t value = 0) {
    SurfaceEvent event {};
    event.input = {SurfaceInput::Kind::Control, uint8_t(key), false, value, delta};
    app.surface(event);
}

void pad(CalculatorApp& app, unsigned index) {
    SurfaceEvent event {};
    event.pad = int(index);
    event.midi.status = 0x90;
    event.midi.value = 100;
    app.surface(event);
}

void key_pad(CalculatorApp& app, Key key, PadLayout layout) {
    for (unsigned i = 0; i < 16; ++i) {
        if (calculator_pad_key(layout, i) == key) {
            pad(app, i);
            return;
        }
    }
    throw std::runtime_error("Key missing from pad layout");
}

void valid_text(const std::string& text, const juce::Typeface::Ptr& face, float height, float width,
                bool allow_ellipsis = false) {
    if (text.empty()) return;
    require(juce::CharPointer_UTF8::isValidString(text.c_str(), int(text.size()) + 1), "Invalid UTF-8");
    const auto string = juce::String::fromUTF8(text.c_str());
    const juce::Font font(juce::FontOptions(face).withHeight(height));
    if (allow_ellipsis) {
        juce::GlyphArrangement glyphs;
        glyphs.addCurtailedLineOfText(font, string, 0, 0, width, true);
        require(glyphs.getBoundingBox(0, glyphs.getNumGlyphs(), true).getWidth() <= width + 1.0f,
                "Ellipsized label exceeds the display");
    } else {
        require(juce::GlyphArrangement::getStringWidth(font, string) <= width, "Display value too wide: " + text);
    }
}

auto model_snapshot(const Calculator& calc) {
    std::vector<std::pair<std::string, std::string>> history;
    for (int i = 0; i < calc.tape_count(); ++i)
        history.emplace_back(calc.tape_expression_at(i), calc.tape_at(i));
    return std::make_tuple(std::string(calc.result()), std::string(calc.expression()),
                           std::string(calc.saved_number()), std::string(calc.error_message()),
                           calc.has_memory(), calc.error(), calc.tape_index(), calc.decimals(), history);
}

void model_fuzz(std::mt19937& random, const juce::Typeface::Ptr& face) {
    Calculator calc;
    for (unsigned key = 0; key <= unsigned(Key::Redo); ++key) {
        for (auto input : {Key::AllClear, Key::D5, Key::Div, Key::D0, Key::Equals}) calc.press(input);
        require(calc.error(), "Division by zero did not enter the error state");
        calc.press(Key(key));
        require(!calc.error(), "Key did not clear error: " + std::to_string(key));
    }
    for (auto input : {Key::AllClear, Key::D5, Key::Sign, Key::Sqrt}) calc.press(input);
    require(calc.error() && std::string(calc.error_message()) == "Cannot find that root",
            "Negative square root did not report a domain error");

    for (unsigned step = 0; step < fuzz_steps; ++step) {
        if (step % 32 == 0) {
            calc.close_tape();
            calc.set_decimals(-1);
            calc.press(Key::AllClear);
            require(std::string(calc.result()) == "0" && !calc.error(), "AC did not restore zero");
        }
        const unsigned action = random() % 32;
        if (action == 28) calc.scroll_tape(1);
        else if (action == 29) calc.scroll_tape(-1);
        else if (action == 30) calc.set_decimals(int(random() % 8) - 1);
        else if (action == 31) calc.close_tape();
        else calc.press(Key(action));
        require(*calc.result(), "Empty model result");
        valid_text(calc.result(), face, 18, 274);
        valid_text(calc.expression(), face, 10, 274, true);
        valid_text(calc.saved_number(), face, 9, 132, true);
        valid_text(calc.error_message(), face, 12, 274, true);
        if (step % 11 == 0) {
            calc.close_tape();
            calc.press(Key::D1); // An edit with a complete replay prefix.
            const auto before = model_snapshot(calc);
            calc.press(Key::Undo);
            calc.press(Key::Redo);
            require(model_snapshot(calc) == before, "Undo/redo changed state at step " + std::to_string(step));
        }
    }
}

void open_settings(CalculatorApp& app) {
    button(app, Button::Shift);
    button(app, Button::TopLeft);
    button(app, Button::Shift, false);
}

void app_fuzz(std::mt19937& random, const juce::Typeface::Ptr& face, PadLayout layout) {
    Session session;
    CalculatorApp app;
    app.attach(session);
    if (layout == PadLayout::Calculator) {
        open_settings(app);
        button(app, Button::WheelPush);
        button(app, Button::TopLeft);
    }
    require(app.view().settings.layout == layout, "Wrong starting pad layout");
    for (auto key : {Key::D1, Key::Add, Key::D2}) key_pad(app, key, layout);
    button(app, Button::NoteRepeat);
    control(app, Control::Wheel, 1);
    require(app.view().page == Page::History, "Wheel did not open history");
    control(app, Control::Wheel, -1);
    button(app, Button::WheelPush);
    require(app.view().result == "3", "Wheel did not reuse history");

    constexpr std::array buttons {Button::Erase, Button::NoteRepeat, Button::Minus, Button::Plus,
                                   Button::TopLeft, Button::TopMiddle, Button::TopRight, Button::WheelPush};
    for (unsigned step = 0; step < fuzz_steps; ++step) {
        const unsigned action = random() % 16;
        if (action < 8) {
            const bool shifted = random() % 4 == 0;
            if (shifted) button(app, Button::Shift);
            if (action < 4) pad(app, random() % 16);
            else button(app, buttons[random() % buttons.size()]);
            if (shifted) button(app, Button::Shift, false);
        } else if (action < 10) {
            control(app, Control::Wheel, action == 8 ? -1 : 1);
        } else if (action < 12) {
            control(app, Control::K1, 0, uint8_t(random() % 128));
        } else if (action == 12) {
            if (app.view().page == Page::Settings) button(app, Button::TopLeft);
            else open_settings(app);
        } else if (action == 13) {
            const auto page = app.view().page;
            app.power_pressed();
            require(app.view().page == Page::Power, "Power menu did not open");
            control(app, Control::Wheel, 2);
            require(app.view().power_row == 2, "Power Cancel was not selected");
            button(app, Button::WheelPush); // Cancel is the only confirmed power action.
            require(app.view().page == page, "Power cancel did not restore the page");
        } else {
            button(app, Button::Shift);
            button(app, action == 14 ? Button::Erase : Button::TopRight);
            button(app, Button::Shift, false);
        }

        const auto view = app.view();
        require(!app.finished() && !view.result.empty(), "Invalid app state at step " + std::to_string(step));
        require(view.history_count >= 0 && view.history_count <= Calculator::tape_capacity, "History exceeded capacity");
        valid_text(view.result, face, 18, 274);
        valid_text(view.expression, face, 10, 274, true);
        valid_text(view.saved, face, 9, 132, true);
        valid_text(view.error, face, 12, 274, true);
        for (const auto& row : view.history) {
            valid_text(row.expression, face, 9, 171, true);
            valid_text(row.result, face, 9, 111, true);
        }
    }
}

void fuzz(unsigned seed) {
    std::fprintf(stderr, "Calculator fuzz seed %u\n", seed);
    std::mt19937 random(seed);
    const auto face = calculator_typeface();
    model_fuzz(random, face);
    app_fuzz(random, face, PadLayout::Mpc);
    app_fuzz(random, face, PadLayout::Calculator);
}

void threads() {
    Session session;
    CalculatorApp app;
    app.attach(session);
    std::atomic<unsigned> ready {0};
    std::atomic<bool> start {false}, stop {false};
    std::array<unsigned, 4> iterations {};
    auto run = [&](unsigned index, auto task, auto pause) {
        return std::thread([&, index, task, pause] {
            ++ready;
            while (!start.load()) std::this_thread::yield();
            while (!stop.load()) {
                task(iterations[index]++);
                std::this_thread::sleep_for(pause);
            }
        });
    };
    AudioBlock audio_in {}, audio_out {};
    SurfaceLights lights;
    juce::Image image(juce::Image::ARGB, screen_width, screen_height, true);
    std::array workers {
        run(0, [&](unsigned n) {
            pad(app, n % 16);
            session.held.store(1u << (n % 16));
            if (n % 17 == 0) {
                button(app, Button::Shift);
                button(app, Button::Erase);
                button(app, Button::Shift, false);
            }
            control(app, Control::K1, 0, uint8_t(n % 128));
        }, 500us),
        run(1, [&](unsigned) { app.lights(lights, std::chrono::steady_clock::now()); }, 500us),
        run(2, [&](unsigned) {
            juce::Graphics graphics(image);
            app.draw(graphics);
        }, 8ms),
        run(3, [&](unsigned) { app.render(audio_in, audio_out); }, 500us)
    };
    while (ready.load() != workers.size()) std::this_thread::yield();
    start.store(true);
    std::this_thread::sleep_for(3s);
    stop.store(true);
    for (auto& worker : workers) worker.join();
    for (auto count : iterations) require(count > 1, "Worker did not exercise its callback");
    require(!app.finished(), "Thread stress requested exit");
    std::puts("Calculator MIDI, lights, screen and audio thread stress passed");
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string(argv[1]) == "threads") {
            threads();
        } else if (argc >= 2 && argc <= 3 && std::string(argv[1]) == "fuzz") {
            if (argc == 3) {
                fuzz(unsigned(std::stoul(argv[2])));
            } else {
                fuzz(12345);
                fuzz(0x4d5043);
                if (std::getenv("CALCULATOR_FUZZ_RANDOM")) fuzz(std::random_device{}());
            }
        } else {
            throw std::runtime_error("Usage: calculator-stress fuzz [seed] | threads");
        }
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
