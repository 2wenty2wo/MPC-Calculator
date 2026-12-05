// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "calculator/calculator.h"
#include <functional>
#include <string>
#include <vector>

// The visible part of the plane. y keeps square pixels: y half-span = x half-span × rows / columns.
struct GraphWindow {
    double half_x = 10, x_center = 0, y_center = 0;
};

// The x a plot column stands for: column 0 is the left edge, columns - 1 the right.
inline double graph_column_x(const GraphWindow& window, int column, int columns) {
    return window.x_center - window.half_x + 2 * window.half_x * column / (columns - 1);
}

// Searches over any y(x) across the window's plot columns, left to right. Roots bisect each sign change
// and skip poles. Extrema refine each sampled peak (maximum) or dip and skip pole jumps.
// ponytail: a zero that only touches (x²) has no sign change and is missed; use graph_extrema for it.
std::vector<double> graph_roots(const std::function<double(double)>& f, const GraphWindow& window, int columns);
std::vector<double> graph_extrema(const std::function<double(double)>& f, const GraphWindow& window, int columns,
                                  bool maximum);

// A y = f(x) formula typed on the pads, evaluated with tinyexpr in doubles:
// plotting needs a few hundred fast points, not CalcManager's exact rationals.
class Graph {
public:
    Graph();
    ~Graph();
    Graph(const Graph&) = delete;
    Graph& operator=(const Graph&) = delete;

    // Appends a key's token. Backspace removes the last token, AllClear all of them.
    // Keys with no meaning in a formula (=, %, memory, undo) do nothing.
    void press(Calculator::Key key);
    const std::string& formula() const { return formula_; } // As shown: "sin(x)+2"
    const std::string& expression() const { return expression_; } // As parsed: "sin(x)+2", brackets closed, × implied
    bool valid() const { return compiled_ != nullptr; }
    double at(double x) const; // NaN when the formula is invalid or undefined at x
    // One y per column across the window; NaN where undefined or not finite.
    std::vector<float> sample(const GraphWindow& window, int columns) const;
    std::vector<double> roots(const GraphWindow& window, int columns) const {
        return graph_roots([this](double x) { return at(x); }, window, columns);
    }

private:
    void rebuild();
    std::vector<Calculator::Key> tokens_;
    std::string formula_, expression_;
    mutable double x_ = 0;
    void* compiled_ = nullptr; // te_expr*, owned
};
