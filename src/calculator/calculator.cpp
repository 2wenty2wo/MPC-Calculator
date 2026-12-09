// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Kerem Kilic (Ellic Studio)
#include "calculator/calculator.h"

// CalcManager lives in build/deps/ (see calcmanager.mk -I flags). Angle brackets
// so tests/test_layout.py does not treat these as src/ layer includes.
#include <CalculatorManager.h>
#include <CalculatorResource.h>
#include <Command.h>

#include <algorithm>
#include <deque>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

using CalculationManager::Command;
using CalculationManager::CalculatorManager;

namespace {

std::string narrow(const std::wstring& w) {
    std::string out;
    out.reserve(w.size());
    for (wchar_t ch : w) {
        if (ch <= 0x7f) out.push_back(char(ch));
        else {
            unsigned c = unsigned(ch);
            if (c <= 0x7ff) {
                out.push_back(char(0xc0 | (c >> 6)));
                out.push_back(char(0x80 | (c & 0x3f)));
            } else {
                out.push_back(char(0xe0 | (c >> 12)));
                out.push_back(char(0x80 | ((c >> 6) & 0x3f)));
                out.push_back(char(0x80 | (c & 0x3f)));
            }
        }
    }
    return out;
}

// Strip grouping commas for comparisons / numeric parsing of display.
std::string ungroup(std::string s) {
    s.erase(std::remove(s.begin(), s.end(), ','), s.end());
    return s;
}

// Standard has no bracket keys: its only brackets wrap functions, and it shows them bare.
template <class Text> void strip_brackets(Text& s) {
    s.erase(std::remove_if(s.begin(), s.end(), [](auto ch) { return ch == '(' || ch == ')'; }), s.end());
}

class ResourceProvider : public CalculationManager::IResourceProvider {
public:
    std::wstring GetCEngineString(std::wstring_view id) override {
        if (id == L"sDecimal") return L".";
        if (id == L"sThousand") return L",";
        if (id == L"sGrouping") return L"3;0";

        static const std::unordered_map<std::wstring_view, std::wstring> strings = {
            {L"0", L"\u00B1"}, {L"1", L"C"}, {L"2", L"CE"}, {L"3", L"\u232B"},
            {L"4", L"."}, {L"5", L""},
            {L"11", L"\u00F7"}, {L"12", L"\u00D7"}, {L"13", L"+"}, {L"14", L"\u2212"},
            {L"30", L"\u221A"}, {L"38", L"%"}, {L"41", L"="},
            {L"45", L"M+"}, {L"46", L"M-"},
            {L"50", L"0"}, {L"51", L"1"}, {L"52", L"2"}, {L"53", L"3"}, {L"54", L"4"},
            {L"55", L"5"}, {L"56", L"6"}, {L"57", L"7"}, {L"58", L"8"}, {L"59", L"9"},
            {L"97", L"negate"},
            // Scientific mode. Trig names are the same in DEG and RAD; the screen shows the mode.
            {L"17", L"^"}, {L"22", L"sin"}, {L"23", L"cos"}, {L"24", L"tan"}, {L"28", L"ln"},
            {L"29", L"log"}, {L"33", L"fact"}, {L"34", L"1/x"}, {L"40", L"π"},
            {L"48", L"("}, {L"49", L")"},
            {L"67", L"sin"}, {L"68", L"cos"}, {L"69", L"tan"},
            {L"73", L"sin"}, {L"74", L"cos"}, {L"75", L"tan"},
            // Inverse trig (2nd layer), the same in DEG and RAD; 10^x has two ids. The font has no ⁻, so asin, not sin⁻¹.
            {L"70", L"asin"}, {L"71", L"acos"}, {L"72", L"atan"},
            {L"76", L"asin"}, {L"77", L"acos"}, {L"78", L"atan"}, {L"37", L"10^"}, {L"89", L"10^"},
            {L"88", L"e^"}, {L"91", L"sqr"}, {L"94", L"fact"}, {L"95", L"1/"},
            {SIDS_DIVIDEBYZERO, L"Cannot divide by 0"}, {SIDS_DOMAIN, L"Cannot find that root"},
            {SIDS_UNDEFINED, L"Cannot divide by 0"}, {SIDS_POS_INFINITY, L"Number is too large"},
            {SIDS_NEG_INFINITY, L"Number is too large"}, {SIDS_ABORTED, L"Calculation stopped"},
            {SIDS_NOMEM, L"Not enough memory"}, {SIDS_TOOMANY, L"Too many operations"},
            {SIDS_OVERFLOW, L"Number is too large"}, {SIDS_NORESULT, L"Cannot find an answer"},
            {SIDS_INSUFFICIENT_DATA, L"Not enough numbers"}, {SIDS_ERR_INPUT_OVERFLOW, L"Number is too large"},
            {SIDS_ERR_OUTPUT_OVERFLOW, L"Number is too large"},
        };
        auto it = strings.find(id);
        return it == strings.end() ? std::wstring() : it->second;
    }
};

class Display : public ICalcDisplay {
public:
    std::wstring primary {L"0"};
    std::wstring expression;
    std::wstring saved;
    bool is_error = false;
    bool scientific = false;
    unsigned history_added = 0;

    void SetPrimaryDisplay(const std::wstring& displayString, bool isError) override {
        primary = displayString;
        is_error = isError;
    }
    void SetIsInError(bool isInError) override { is_error = isInError; }
    void SetExpressionDisplay(
        _Inout_ std::shared_ptr<std::vector<std::pair<std::wstring, int>>> const& tokens,
        _Inout_ std::shared_ptr<std::vector<std::shared_ptr<IExpressionCommand>>> const&) override {
        expression.clear();
        if (!tokens) return;
        for (size_t i = 0; i < tokens->size(); ++i) {
            if (i) expression += L' ';
            expression += (*tokens)[i].first;
        }
        if (!scientific) strip_brackets(expression);
    }
    void SetParenthesisNumber(unsigned int) override {}
    void OnNoRightParenAdded() override {}
    void MaxDigitsReached() override {}
    void BinaryOperatorReceived() override {}
    void OnHistoryItemAdded(unsigned int) override { ++history_added; }
    void SetMemorizedNumbers(const std::vector<std::wstring>& memory) override {
        saved = memory.empty() ? L"" : memory.front();
    }
    void MemoryItemChanged(unsigned int) override {}
    void InputChanged() override {}
};

Command to_command(Calculator::Key key) {
    using K = Calculator::Key;
    switch (key) {
    case K::D0: return Command::Command0;
    case K::D1: return Command::Command1;
    case K::D2: return Command::Command2;
    case K::D3: return Command::Command3;
    case K::D4: return Command::Command4;
    case K::D5: return Command::Command5;
    case K::D6: return Command::Command6;
    case K::D7: return Command::Command7;
    case K::D8: return Command::Command8;
    case K::D9: return Command::Command9;
    case K::Dot: return Command::CommandPNT;
    case K::Equals: return Command::CommandEQU;
    case K::Add: return Command::CommandADD;
    case K::Sub: return Command::CommandSUB;
    case K::Mul: return Command::CommandMUL;
    case K::Div: return Command::CommandDIV;
    case K::Percent: return Command::CommandPERCENT;
    case K::Sign: return Command::CommandSIGN;
    case K::Sqrt: return Command::CommandSQRT;
    case K::Backspace: return Command::CommandBACK;
    case K::AllClear: return Command::CommandCLEAR;
    case K::Sin: return Command::CommandSIN;
    case K::Cos: return Command::CommandCOS;
    case K::Tan: return Command::CommandTAN;
    case K::Pi: return Command::CommandPI;
    case K::Ln: return Command::CommandLN;
    case K::Log: return Command::CommandLOG;
    case K::Square: return Command::CommandSQR;
    case K::Power: return Command::CommandPWR;
    case K::OpenParen: return Command::CommandOPENP;
    case K::CloseParen: return Command::CommandCLOSEP;
    case K::Reciprocal: return Command::CommandREC;
    case K::Factorial: return Command::CommandFAC;
    case K::ExpE: return Command::CommandPOWE;
    case K::ASin: return Command::CommandASIN;
    case K::ACos: return Command::CommandACOS;
    case K::ATan: return Command::CommandATAN;
    case K::TenPower: return Command::CommandPOW10;
    default: return Command::CommandNULL;
    }
}

} // namespace

struct Calculator::Impl {
    using Value = CalcEngine::Rational;
    using Memory = std::vector<Value>;

    enum class EraseStage { Normal, Equation, Result };

    struct Engine {
        ResourceProvider resources;
        Display display;
        CalculatorManager manager {&display, &resources};
        EraseStage erase_stage = EraseStage::Normal;
        bool radians;
        Engine(bool scientific, bool rad) : radians(rad) {
            display.scientific = scientific;
            if (!scientific) {
                manager.SetStandardMode();
                return;
            }
            manager.SetScientificMode();
            // Standard's 16 digits: 32 do not fit the 320 px screen.
            manager.SetPrecision(16);
            manager.UpdateMaxIntDigits(); // Input cap follows: a 17th digit is ignored, as in Standard.
            if (radians) manager.SendCommand(Command::CommandRAD);
        }
    };
    struct Edit {
        Key key;
        std::optional<Value> tape_recall;
        std::optional<Memory> memory_before;
        std::optional<Value> answer; // Ans: the value it stood for when pressed, so replay matches.
    };
    struct TapeEntry {
        std::string display;
        std::string expression;
        Value value;
    };

    bool scientific = false;
    bool radians_at_clear = false;
    std::unique_ptr<Engine> engine = std::make_unique<Engine>(false, false);
    std::deque<TapeEntry> tape;
    std::vector<Edit> edits, redo;
    Memory memory_at_clear;
    std::optional<Value> value_at_clear; // The number a mode switch kept: the start, not an edit.
    std::optional<Value> last_answer; // Ans. Survives AC and mode switches, as on a TI-83.
    bool replayable = true;

    void apply(const Edit& edit) {
        auto& manager = engine->manager;
        const auto erase_stage = std::exchange(engine->erase_stage, EraseStage::Normal);
        if (edit.tape_recall) {
            manager.SendCommand(Command::CommandCLEAR);
            manager.RecallValue(*edit.tape_recall);
            return;
        }
        if (engine->display.is_error) {
            manager.SendCommand(Command::CommandCLEAR);
            if (edit.key > Key::D9 && edit.key != Key::Dot && edit.key != Key::DoubleZero &&
                edit.key != Key::MemRecall && edit.key != Key::Pi && edit.key != Key::OpenParen &&
                edit.key != Key::AngleToggle && edit.key != Key::Answer) return;
        }
        if (edit.memory_before) manager.SetMemoryValues(*edit.memory_before);
        if (edit.answer) {
            manager.RecallValue(*edit.answer);
            return;
        }
        switch (edit.key) {
        case Key::DoubleZero:
            manager.SendCommand(Command::Command0);
            manager.SendCommand(Command::Command0);
            break;
        case Key::MemPlus: manager.MemorizedNumberAdd(0); break;
        case Key::MemMinus: manager.MemorizedNumberSubtract(0); break;
        case Key::MemRecall:
            if (!manager.MemoryValues().empty()) manager.MemorizedNumberLoad(0);
            break;
        case Key::MemClear: manager.MemorizedNumberClearAll(); break;
        case Key::Answer: break; // Only reached with no answer: the error clear above was the whole job.
        case Key::AngleToggle:
            // An edit, so undo and replay restore the angle that each step ran with.
            engine->radians = !engine->radians;
            manager.SendCommand(engine->radians ? Command::CommandRAD : Command::CommandDEG);
            engine->erase_stage = erase_stage;
            break;
        case Key::Backspace:
            manager.SendCommand(Command::CommandBACK);
            if (erase_stage == EraseStage::Equation) {
                // BACK can leave the equation visible after a bare equals.
                engine->display.expression.clear();
                engine->erase_stage = EraseStage::Result;
            } else if (erase_stage == EraseStage::Result) {
                manager.SendCommand(Command::CommandCENTR);
            }
            break;
        default:
            manager.SendCommand(to_command(edit.key));
            if (edit.key == Key::Equals && !engine->display.is_error)
                engine->erase_stage = EraseStage::Equation;
            break;
        }
    }

    void rebuild() {
        auto memory = engine->manager.MemoryValues();
        engine = std::make_unique<Engine>(scientific, radians_at_clear);
        engine->manager.SetMemoryValues(memory_at_clear);
        if (value_at_clear) engine->manager.RecallValue(*value_at_clear);
        for (const auto& edit : edits) apply(edit);
        engine->manager.SetMemoryValues(memory);
    }

    void record(Edit edit) {
        const auto history_before = engine->display.history_added;
        apply(edit);
        if (history_before != engine->display.history_added) {
            const auto& latest = engine->manager.GetHistoryItems().back()->historyItemVector;
            if (tape.size() == tape_capacity) tape.pop_front();
            auto expression = narrow(latest.expression);
            if (!scientific) strip_brackets(expression);
            tape.push_back({narrow(latest.result), std::move(expression), engine->manager.CurrentValue()});
            last_answer = engine->manager.CurrentValue();
        }

        redo.clear();
        constexpr size_t command_limit = undo_capacity * 4;
        if (edits.size() == command_limit) {
            // Replay needs the complete prefix. Resume at the next AC, whose
            // starting state is known, instead of replaying a truncated suffix.
            edits.clear();
            replayable = false;
        }
        if (replayable) edits.push_back(std::move(edit));
    }

    void clear() {
        engine->manager.SendCommand(Command::CommandCLEAR);
        engine->erase_stage = EraseStage::Normal;
        memory_at_clear = engine->manager.MemoryValues();
        radians_at_clear = engine->radians;
        value_at_clear.reset();
        edits.clear();
        redo.clear();
        replayable = true;
    }

    void switch_mode(bool on) {
        const bool keep = !engine->display.is_error;
        // A number being typed is not in CurrentValue yet: retype it instead.
        const auto shown = engine->display.primary;
        const bool recording = engine->manager.IsEngineRecording();
        const bool typing = keep && recording && shown != L"0"; // A typed or fresh 0 stays 0.

        const Value value = engine->manager.CurrentValue();
        const auto memory = engine->manager.MemoryValues();
        const bool radians = engine->radians;
        scientific = on;
        engine = std::make_unique<Engine>(on, radians);
        engine->manager.SetMemoryValues(memory);
        memory_at_clear = memory;
        radians_at_clear = radians;
        value_at_clear.reset();
        edits.clear();
        redo.clear();
        replayable = true;
        if (typing) {
            for (wchar_t ch : shown) {
                if (ch >= L'0' && ch <= L'9') record({Key(unsigned(Key::D0) + unsigned(ch - L'0')), std::nullopt, std::nullopt, std::nullopt});
                else if (ch == L'.') record({Key::Dot, std::nullopt, std::nullopt, std::nullopt});
            }
            if (!shown.empty() && shown.front() == L'-') record({Key::Sign, std::nullopt, std::nullopt, std::nullopt});
        } else if (keep && !recording && !(value == Value(0))) {
            value_at_clear = value;
            engine->manager.RecallValue(value);
        }
    }
};

Calculator::Calculator() : impl_(std::make_unique<Impl>()) {
    refresh_from_engine();
}

Calculator::~Calculator() = default;

bool Calculator::current_value_equals(int value) const {
    const auto& engine = *impl_->engine;
    return !engine.display.is_error && engine.manager.CurrentValue() == Impl::Value(value);
}

void Calculator::refresh_from_engine() {
    result_ = narrow(impl_->engine->display.primary);
    expression_ = narrow(impl_->engine->display.expression);
    error_ = impl_->engine->display.is_error;
    error_message_ = error_ ? result_ : "";
    // The engine's strings are global; log(0) and ln(−1) share the square-root message.
    if (impl_->scientific && error_message_ == "Cannot find that root") error_message_ = "Invalid input";
    if (error_) result_ = "ERROR";
    has_memory_ = !impl_->engine->manager.MemoryValues().empty();
    saved_number_ = narrow(impl_->engine->display.saved);
    apply_decimals_display();
}

void Calculator::apply_decimals_display() {
    if (error_ || viewing_tape_ || decimals_ < 0) return;
    const auto bare = ungroup(result_);
    const bool negative = !bare.empty() && bare.front() == '-';
    const size_t start = negative ? 1 : 0;
    const size_t point = bare.find('.');
    const auto whole = bare.substr(start, point == std::string::npos ? point : point - start);
    const auto fraction = point == std::string::npos ? std::string{} : bare.substr(point + 1);
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    // Exponents and other non-decimal engine output retain their own format.
    if (whole.empty() || !std::all_of(whole.begin(), whole.end(), digit) ||
        !std::all_of(fraction.begin(), fraction.end(), digit)) return;

    const size_t places = size_t(decimals_);
    std::string digits = whole + fraction.substr(0, places);
    digits.resize(whole.size() + places, '0');
    if (fraction.size() > places && fraction[places] >= '5') {
        size_t carry = digits.size();
        while (carry && digits[carry - 1] == '9') digits[--carry] = '0';
        if (carry) ++digits[carry - 1];
        else digits.insert(digits.begin(), '1');
    }

    std::string grouped = digits.substr(0, digits.size() - places);
    for (size_t end = grouped.size(); end > 3;) {
        end -= 3;
        grouped.insert(end, 1, ',');
    }
    if (places) grouped += '.' + digits.substr(digits.size() - places);
    if (negative && digits.find_first_not_of('0') != std::string::npos) grouped.insert(grouped.begin(), '-');
    result_ = std::move(grouped);
}

void Calculator::press(Key key) {
    using K = Key;
    auto& state = *impl_;
    if (key >= K::VariableX || (key >= K::Sin && !state.scientific)) return;
    if (viewing_tape_ && key != K::Equals) {
        close_tape();
        return;
    }
    if (key == K::Undo || key == K::Redo) {
        auto& from = key == K::Undo ? state.edits : state.redo;
        auto& to = key == K::Undo ? state.redo : state.edits;
        if (!state.replayable || from.empty() || (key == K::Undo && to.size() == undo_capacity)) {
            if (error_) press(K::Backspace);
            return;
        }
        to.push_back(std::move(from.back()));
        from.pop_back();
        state.rebuild();
        viewing_tape_ = false;
        refresh_from_engine();
        return;
    }

    const bool recall_tape = viewing_tape_ && key == K::Equals;
    viewing_tape_ = false;
    if (key == K::AllClear) {
        state.clear();
    } else {
        const bool recovering = state.engine->display.is_error;
        Impl::Edit edit {key, std::nullopt, std::nullopt, std::nullopt};
        if (recall_tape) {
            edit.tape_recall = state.tape[size_t(tape_index_)].value;
        } else if (key == K::Answer) {
            // No answer yet: nothing to recall, but an error still clears, as any key does.
            if (!state.last_answer && !recovering) {
                refresh_from_engine();
                return;
            }
            edit.answer = state.last_answer;
        } else if (key == K::MemRecall ||
                   (!recovering && (key == K::MemPlus || key == K::MemMinus || key == K::MemClear))) {
            const auto& memory = state.engine->manager.MemoryValues();
            if (!recovering && memory.empty() && (key == K::MemRecall || key == K::MemClear)) {
                refresh_from_engine();
                return;
            }
            edit.memory_before = memory;
        }
        state.record(std::move(edit));
    }
    refresh_from_engine();
}

void Calculator::set_scientific(bool on) {
    if (on == impl_->scientific) return;
    impl_->switch_mode(on);
    viewing_tape_ = false;
    refresh_from_engine();
}

bool Calculator::scientific() const { return impl_->scientific; }
bool Calculator::radians() const { return impl_->engine->radians; }

void Calculator::set_decimals(int mode) {
    decimals_ = std::clamp(mode, -1, 6);
    if (!viewing_tape_) refresh_from_engine();
}

int Calculator::tape_count() const {
    return int(impl_->tape.size());
}

const char* Calculator::tape_at(int i) const {
    return i >= 0 && i < tape_count() ? impl_->tape[size_t(i)].display.c_str() : "";
}

const char* Calculator::tape_expression_at(int i) const {
    return i >= 0 && i < tape_count() ? impl_->tape[size_t(i)].expression.c_str() : "";
}

void Calculator::close_tape() {
    if (!viewing_tape_) return;
    viewing_tape_ = false;
    refresh_from_engine();
}

void Calculator::scroll_tape(int delta) {
    const int count = tape_count();
    if (!count || !delta) return;
    if (viewing_tape_) {
        tape_index_ = std::clamp(tape_index_ + std::clamp(delta, -count, count), 0, count - 1);
    } else {
        viewing_tape_ = true;
        tape_index_ = count - 1;
    }
    result_ = tape_at(tape_index_);
    expression_ = "History " + std::to_string(tape_index_ + 1) + " of " + std::to_string(count);
    error_ = false;
}

void Calculator::seek_tape(int index) {
    const int count = tape_count();
    if (!count) return;
    index = std::clamp(index, 0, count - 1);
    if (viewing_tape_ && tape_index_ == index) return;
    viewing_tape_ = true;
    tape_index_ = index;
    result_ = tape_at(tape_index_);
    expression_ = "History " + std::to_string(tape_index_ + 1) + " of " + std::to_string(count);
    error_ = false;
}
