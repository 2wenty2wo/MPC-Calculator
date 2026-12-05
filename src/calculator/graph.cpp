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
        zeros {"00", "00"}, sqrt {"√(", "sqrt("},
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
    if (key == K::Sign) {
        if (tokens_.empty()) return; // Nothing to negate yet.
        negated_ = !negated_; // ± negates the whole formula: y = −(…).
    } else if (key == K::Backspace) {
        if (tokens_.empty()) return;
        tokens_.pop_back();
        if (tokens_.empty()) negated_ = false;
    } else if (key == K::AllClear) {
        tokens_.clear();
        negated_ = false;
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
        const bool reads_as_digits = digit(key) || key == K::Reciprocal; // 2 then 1/x is not "21/x".
        if (i && ((ends_value(tokens_[i - 1]) && starts_value(key)) ||
                  (digit(key) && ends_value(tokens_[i - 1]) && !digit(tokens_[i - 1])))) {
            expression_ += '*';
            if (reads_as_digits) formula_ += "×";
        }
        formula_ += part->shown;
        expression_ += part->parsed;
        for (const char* c = part->parsed; *c; ++c) open += *c == '(' ? 1 : *c == ')' ? -1 : 0;
    }
    expression_.append(size_t(std::max(open, 0)), ')');
    if (negated_) {
        formula_ = "−(" + formula_ + ")";
        expression_ = "-(" + expression_ + ")";
    }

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
        const double y = at(graph_column_x(window, column, columns));
        if (std::isfinite(y) && std::abs(y) < 1e30) ys[size_t(column)] = float(y);
    }
    return ys;
}

std::vector<double> Graph::roots(const GraphWindow& window, int columns) const {
    std::vector<double> found;
    if (!compiled_ || columns < 2) return found;
    std::vector<double> xs(static_cast<size_t>(columns)), ys(static_cast<size_t>(columns));
    for (int column = 0; column < columns; ++column) {
        xs[size_t(column)] = graph_column_x(window, column, columns);
        ys[size_t(column)] = at(xs[size_t(column)]);
    }
    for (size_t c = 0; c < xs.size(); ++c) {
        // A column that lands exactly on zero counts, unless it is part of a flat run (y = 0 is no zero to jump to).
        if (ys[c] == 0) {
            if ((c == 0 || ys[c - 1] != 0) && (c + 1 == ys.size() || ys[c + 1] != 0)) found.push_back(xs[c]);
            continue;
        }
        if (c + 1 == xs.size()) break;
        const double fa = ys[c], fb = ys[c + 1];
        if (!std::isfinite(fa) || !std::isfinite(fb) || fb == 0 || (fa < 0) == (fb < 0)) continue;
        double lo = xs[c], hi = xs[c + 1], flo = fa;
        for (int step = 0; step < 64 && lo != hi; ++step) {
            const double mid = (lo + hi) / 2, fm = at(mid);
            if (fm == 0) { lo = hi = mid; break; }
            if ((fm < 0) == (flo < 0)) { lo = mid; flo = fm; } else { hi = mid; }
        }
        const double x = (lo + hi) / 2;
        // A sign change across a pole (1/x, tan) bisects to a huge value, not a zero.
        if (std::abs(at(x)) < 1e-6) found.push_back(std::abs(x) < 1e-12 * window.half_x ? 0 : x);
    }
    return found;
}
