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
    default: return Command::CommandNULL;
    }
}

} // namespace

struct Calculator::Impl {
    using Value = CalcEngine::Rational;
    using Memory = std::vector<Value>;

    struct Engine {
        ResourceProvider resources;
        Display display;
        CalculatorManager manager {&display, &resources};
        Engine() { manager.SetStandardMode(); }
    };
    struct Edit {
        Key key;
        std::optional<Value> tape_recall;
        std::optional<Memory> memory_before;
    };
    struct TapeEntry {
        std::string display;
        std::string expression;
        Value value;
    };

    std::unique_ptr<Engine> engine = std::make_unique<Engine>();
    std::deque<TapeEntry> tape;
    std::vector<Edit> edits, redo;
    Memory memory_at_clear;
    bool replayable = true;

    void apply(const Edit& edit) {
        auto& manager = engine->manager;
        if (edit.tape_recall) {
            manager.SendCommand(Command::CommandCLEAR);
            manager.RecallValue(*edit.tape_recall);
            return;
        }
        if (engine->display.is_error) {
            manager.SendCommand(Command::CommandCLEAR);
            if (edit.key > Key::D9 && edit.key != Key::Dot && edit.key != Key::DoubleZero &&
                edit.key != Key::MemRecall) return;
        }
        if (edit.memory_before) manager.SetMemoryValues(*edit.memory_before);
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
        case Key::Backspace: {
            // Digit BACK only works while recording a non-empty entry. After a
            // binary '=', BACK clears the equation but leaves the result; a
            // further Erase with nothing left to delete follows with CE. Bare
            // "n =" leaves an equation BACK cannot clear, so clear its display here.
            const bool can_delete_digit = manager.IsEngineRecording() && !manager.IsInputEmpty();
            const auto expression_before = engine->display.expression;
            const auto primary_before = engine->display.primary;
            manager.SendCommand(Command::CommandBACK);
            if (!can_delete_digit) {
                const bool unchanged = engine->display.expression == expression_before
                                    && engine->display.primary == primary_before;
                if (unchanged && !expression_before.empty() && expression_before.back() == L'=')
                    engine->display.expression.clear();
                else if (expression_before.empty() || unchanged)
                    manager.SendCommand(Command::CommandCENTR);
            }
            break;
        }
        default: manager.SendCommand(to_command(edit.key)); break;
        }
    }

    void rebuild() {
        auto memory = engine->manager.MemoryValues();
        engine = std::make_unique<Engine>();
        engine->manager.SetMemoryValues(memory_at_clear);
        for (const auto& edit : edits) apply(edit);
        engine->manager.SetMemoryValues(memory);
    }

    void record(Edit edit) {
        const auto history_before = engine->display.history_added;
        apply(edit);
        if (history_before != engine->display.history_added) {
            const auto& latest = engine->manager.GetHistoryItems().back()->historyItemVector;
            if (tape.size() == tape_capacity) tape.pop_front();
            tape.push_back({narrow(latest.result), narrow(latest.expression), engine->manager.CurrentValue()});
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
        memory_at_clear = engine->manager.MemoryValues();
        edits.clear();
        redo.clear();
        replayable = true;
    }
};

Calculator::Calculator() : impl_(std::make_unique<Impl>()) {
    refresh_from_engine();
}

Calculator::~Calculator() = default;

void Calculator::refresh_from_engine() {
    result_ = narrow(impl_->engine->display.primary);
    expression_ = narrow(impl_->engine->display.expression);
    error_ = impl_->engine->display.is_error;
    error_message_ = error_ ? result_ : "";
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
        Impl::Edit edit {key, std::nullopt, std::nullopt};
        if (recall_tape) {
            edit.tape_recall = state.tape[size_t(tape_index_)].value;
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
