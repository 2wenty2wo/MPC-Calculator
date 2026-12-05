// SPDX-License-Identifier: AGPL-3.0-only
#include "calculator/graph.h"
#include <tinyexpr.h>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
using K = Calculator::Key;

struct Token {
    const char* shown;
    const char* parsed;
};

// nullptr: the key has no place in a formula.
const Token* token(K key) {
    static const Token digits[] = {{"0","0"},{"1","1"},{"2","2"},{"3","3"},{"4","4"},
                                   {"5","5"},{"6","6"},{"7","7"},{"8","8"},{"9","9"}};
    static const Token dot {".", "."}, add {"+", "+"}, sub {"−", "-"}, mul {"×", "*"}, div {"÷", "/"},
        zeros {"00", "00"}, sqrt {"√(", "sqrt("}, sign {"−", "-"},
        sin {"sin(", "sin("}, cos {"cos(", "cos("}, tan {"tan(", "tan("}, pi {"π", "pi"},
        ln {"ln(", "ln("}, log {"log(", "log10("}, square {"²", "^2"}, power {"^", "^"},
        open {"(", "("}, close {")", ")"}, reciprocal {"1/(", "1/("}, factorial {"!(", "fac("},
        exp {"e^(", "exp("}, x {"x", "x"}, abs {"abs(", "abs("}, e {"e", "e"};
    if (key <= K::D9) return &digits[unsigned(key)];
    switch (key) {
    case K::Dot: return &dot;
    case K::Add: return &add;
    case K::Sub: return &sub;
    case K::Mul: return &mul;
    case K::Div: return &div;
    case K::DoubleZero: return &zeros;
    case K::Sqrt: return &sqrt;
    case K::Sign: return &sign;
    case K::Sin: return &sin;
    case K::Cos: return &cos;
    case K::Tan: return &tan;
    case K::Pi: return &pi;
    case K::Ln: return &ln;
    case K::Log: return &log;
    case K::Square: return &square;
    case K::Power: return &power;
    case K::OpenParen: return &open;
    case K::CloseParen: return &close;
    case K::Reciprocal: return &reciprocal;
    case K::Factorial: return &factorial;
    case K::ExpE: return &exp;
    case K::VariableX: return &x;
    case K::Abs: return &abs;
    case K::Euler: return &e;
    default: return nullptr;
    }
}

bool digit(K key) { return key <= K::D9 || key == K::Dot || key == K::DoubleZero; }
// A value has just ended: 2x, x(…), )x, x² π and )sin( multiply.
bool ends_value(K key) {
    return digit(key) || key == K::VariableX || key == K::Pi || key == K::Euler || key == K::CloseParen ||
           key == K::Square;
}
bool starts_value(K key) {
    return key == K::VariableX || key == K::Pi || key == K::Euler || key == K::OpenParen ||
           key == K::Sqrt || key == K::Reciprocal || key == K::Abs || (key >= K::Sin && key <= K::Log) ||
           key == K::Factorial || key == K::ExpE;
}
} // namespace

Graph::Graph() = default;

Graph::~Graph() {
    te_free(static_cast<te_expr*>(compiled_));
}

void Graph::press(Calculator::Key key) {
    if (key == K::Backspace) {
        if (tokens_.empty()) return;
        tokens_.pop_back();
    } else if (key == K::AllClear) {
        tokens_.clear();
    } else if (token(key)) {
        tokens_.push_back(key);
    } else {
        return;
    }
    rebuild();
}

void Graph::rebuild() {
    formula_.clear();
    expression_.clear();
    int open = 0;
    for (size_t i = 0; i < tokens_.size(); ++i) {
        const auto key = tokens_[i];
        const auto* part = token(key);
        if (i && ((ends_value(tokens_[i - 1]) && starts_value(key)) ||
                  (digit(key) && ends_value(tokens_[i - 1]) && !digit(tokens_[i - 1]))))
            expression_ += '*';
        formula_ += part->shown;
        expression_ += part->parsed;
        for (const char* c = part->parsed; *c; ++c) open += *c == '(' ? 1 : *c == ')' ? -1 : 0;
    }
    expression_.append(size_t(std::max(open, 0)), ')');

    te_free(static_cast<te_expr*>(compiled_));
    compiled_ = nullptr;
    if (expression_.empty()) return;
    const te_variable variables[] {{"x", &x_, TE_VARIABLE, nullptr}};
    int error = 0;
    compiled_ = te_compile(expression_.c_str(), variables, 1, &error);
}

double Graph::at(double x) const {
    if (!compiled_) return std::numeric_limits<double>::quiet_NaN();
    x_ = x;
    return te_eval(static_cast<const te_expr*>(compiled_));
}

std::vector<float> Graph::sample(const GraphWindow& window, int columns) const {
    std::vector<float> ys(size_t(std::max(columns, 0)), std::numeric_limits<float>::quiet_NaN());
    if (!compiled_ || columns < 2) return ys;
    for (int column = 0; column < columns; ++column) {
        const double x = window.x_center - window.half_x + 2 * window.half_x * column / (columns - 1);
        const double y = at(x);
        if (std::isfinite(y) && std::abs(y) < 1e30) ys[size_t(column)] = float(y);
    }
    return ys;
}
