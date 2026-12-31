#include "../math_core.h"
#include <cstdlib>
#include <iostream>
#include <random>

static void require(bool passed, const std::string &message) {
  if (!passed) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
static bool near(double actual, double expected, double tolerance = 1e-11) {
  return std::abs(actual - expected) <= tolerance * std::max(1.0, std::abs(expected));
}
static inkMath::Expression compile(const std::string &text) {
  inkMath::Expression expression;
  std::string error;
  require(expression.parse(text, error), "parse " + text + ": " + error);
  return expression;
}
static void value(const std::string &text, double expected, double x = 0,
                  inkMath::AngleMode mode = inkMath::AngleMode::Radians, double ans = 0) {
  const auto result = compile(text).evaluate(x, mode, ans);
  require(result.ok && near(result.value, expected), "evaluate " + text + ": " + result.error);
}
static void domains() {
  for (const std::string text : {"1/0", "mod(1,0)", "1%0", "sqrt(-1)", "ln(0)",
       "log(-1)", "log2(0)", "log(2,1)", "log(2,-1)", "asin(2)", "acos(-2)",
       "acosh(0)", "atanh(1)", "atanh(-1)", "atan2(0,0)", "(-1)^0.5", "0^0",
       "0^-1", "171!", "(-1)!", "1.5!", "exp(10000)", "1e308*1e308",
       "ncr(2,3)", "npr(171,1)", "ncr(2.5,1)"}) {
    const auto result = compile(text).evaluate();
    require(!result.ok && !result.error.empty(), "domain rejection " + text);
  }
  require(!compile("tan(90)").evaluate(0, inkMath::AngleMode::Degrees).ok,
          "degree tangent pole is rejected");
  require(!compile("tan(pi/2)").evaluate().ok, "radian tangent pole is rejected");
  require(!compile("x").evaluate(std::numeric_limits<double>::infinity()).ok,
          "nonfinite x is rejected");
  require(!compile("Ans").evaluate(0, inkMath::AngleMode::Radians,
                                  std::numeric_limits<double>::quiet_NaN()).ok,
          "nonfinite Ans is rejected");
}
static void malformed() {
  for (const std::string text : {"", " ", "x+", "*2", "()", "sin()", "(1", "1)",
       "sin 2", "unknown(1)", "nan", "infinity", "1.2.3", "2 3", "2..4", ".",
       "1e9999", "min(1)", "sin(1,2)", "max(1,2,3)", "1,2", "2**3", "2^^3",
       "sqrt(-)", "fopen(1)", "system(1)", "x=2", "[1]"}) {
    inkMath::Expression expression = compile("42");
    std::string error;
    require(!expression.parse(text, error) && !error.empty(), "syntax rejection " + text);
    require(expression.evaluate().ok && expression.evaluate().value == 42,
            "invalid reparse preserves compiled expression");
  }
  std::string error;
  inkMath::Expression expression;
  require(!expression.parse(std::string(inkMath::maxInputLength + 1, '1'), error),
          "input length is bounded");
  require(!expression.parse(std::string(100, '(') + "1" + std::string(100, ')'), error),
          "parenthesis nesting is bounded");
  require(!expression.parse(std::string(100, '-') + "1", error), "unary nesting is bounded");
  std::string flat = "1";
  for (int i = 0; i < 249; ++i) flat += "+1";
  require(expression.parse(flat, error) && expression.evaluate().value == 250,
          "large flat expression evaluates iteratively");
  for (int i = 0; i < 300; ++i) flat += "+1";
  require(!expression.parse(flat, error), "token/operation count is bounded");
  // Reproducible hostile-input smoke: no unbounded evaluation or parser crashes.
  const std::string alphabet = "0123456789xpiAns()+-*/^!%., _abcdefghijklmnopqrstuvwxyz";
  std::mt19937 random(1400);
  for (int iteration = 0; iteration < 2500; ++iteration) {
    std::string candidate;
    const auto length = random() % 80;
    for (unsigned i = 0; i < length; ++i) candidate += alphabet[random() % alphabet.size()];
    if (expression.parse(candidate, error)) {
      const auto result = expression.evaluate(0.25);
      require(!result.ok || std::isfinite(result.value), "fuzz result is finite or rejected");
      require(expression.operationCount() <= inkMath::maxNodes, "fuzz operations remain bounded");
    }
  }
}
static void checkPlot(const inkMath::Plot &plot, const std::string &name) {
  require(plot.ok && !plot.paths.empty(), name + ": " + plot.error);
  std::size_t count = 0;
  for (const auto &path : plot.paths) {
    require(path.size() >= 2, name + " has drawable segments");
    for (const auto &point : path) {
      require(std::isfinite(point.x) && std::isfinite(point.y) && point.x >= 0 && point.x <= 1 &&
                  point.y >= 0 && point.y <= 1, name + " points are finite and clipped");
      ++count;
    }
  }
  require(count <= inkMath::maxPlotPoints, name + " point budget");
}
static void graphs() {
  const auto parabola = inkMath::sampleGraph(compile("x^2"));
  checkPlot(parabola, "parabola");
  require(parabola.ymin < 0 && parabola.ymax > 24 && parabola.paths.size() == 1,
          "parabola auto range shows its vertex and curve in one path");
  checkPlot(inkMath::sampleGraph(compile("0")), "constant zero");
  checkPlot(inkMath::sampleGraph(compile("42")), "constant nonzero");
  const auto inverse = inkMath::sampleGraph(compile("1/x"));
  checkPlot(inverse, "inverse");
  require(inverse.paths.size() >= 2, "inverse splits at zero");
  for (const auto &path : inverse.paths)
    require(!(path.front().x < 0.5 && path.back().x > 0.5), "inverse never bridges its pole");
  inkMath::PlotOptions options;
  options.automaticY = false; options.ymin = -5; options.ymax = 5;
  const auto offsetPole = inkMath::sampleGraph(compile("1/(x-0.137)"), options);
  checkPlot(offsetPole, "non-grid inverse pole");
  const double pole = (0.137 - options.xmin) / (options.xmax - options.xmin);
  for (const auto &path : offsetPole.paths)
    require(!(path.front().x < pole && path.back().x > pole), "adaptive split avoids non-grid pole bridge");
  options.xmin = -inkMath::pi; options.xmax = inkMath::pi;
  const auto tangent = inkMath::sampleGraph(compile("tan(x)"), options);
  checkPlot(tangent, "tangent");
  for (const auto &path : tangent.paths)
    for (double tangentPole : {0.25, 0.75})
      require(!(path.front().x < tangentPole && path.back().x > tangentPole),
              "tangent never bridges either pole");
  options = {};
  const auto root = inkMath::sampleGraph(compile("sqrt(x)"), options);
  checkPlot(root, "sqrt domain");
  for (const auto &path : root.paths)
    for (const auto &point : path) require(point.x >= 0.5 - 1e-12, "sqrt excludes negative x");
  require(!inkMath::sampleGraph(compile("sqrt(-1)"), options).ok, "all-invalid graph rejected");
  options.automaticY = false; options.ymin = -1; options.ymax = 1;
  const auto steep = inkMath::sampleGraph(compile("100000*x"), options);
  checkPlot(steep, "steep continuous line");
  require(steep.paths.size() == 1, "steep continuous line is clipped rather than split");
  options.ymin = 10; options.ymax = 11;
  require(!inkMath::sampleGraph(compile("0"), options).ok, "out-of-view curve reported");
  options.xmax = options.xmin;
  require(!inkMath::sampleGraph(compile("x"), options).ok, "empty x range rejected");
  options = {}; options.samples = 100000;
  require(!inkMath::sampleGraph(compile("x"), options).ok, "sample budget enforced");
  options = {}; options.automaticY = false; options.ymax = options.ymin;
  require(!inkMath::sampleGraph(compile("x"), options).ok, "empty y range rejected");
  options = {}; options.mode = inkMath::AngleMode::Degrees; options.xmin = -180; options.xmax = 180;
  checkPlot(inkMath::sampleGraph(compile("sin(x)"), options), "degree-mode sine");
}
static void quadraticEquations() {
  using inkMath::EquationKind;
  using inkMath::solveQuadratic;
  auto roots = solveQuadratic(1, -3, 2);
  require(roots.ok && roots.kind == EquationKind::TwoReal && roots.first == 1 && roots.second == 2,
          "two positive roots");
  roots = solveQuadratic(-2, -4, -2);
  require(roots.ok && roots.kind == EquationKind::RepeatedReal && roots.first == -1 && roots.second == -1,
          "repeated negative root");
  roots = solveQuadratic(-1, 4, -13);
  require(roots.ok && roots.kind == EquationKind::Complex && roots.first == 2 && roots.imaginary == 3,
          "complex conjugate roots with negative leading coefficient");
  const auto display = inkMath::formatEquationResult(roots);
  require(display.find("2 + 3 i") != std::string::npos && display.find("2 - 3 i") != std::string::npos,
          "both complex conjugates visible");
  roots = solveQuadratic(1, 0, 0);
  require(roots.ok && roots.kind == EquationKind::RepeatedReal && roots.first == 0,
          "double zero root");
  roots = solveQuadratic(3, 6, 0);
  require(roots.ok && roots.first == -2 && roots.second == 0, "zero constant");
  roots = solveQuadratic(0, -4, 12);
  require(roots.ok && roots.kind == EquationKind::Linear && roots.first == 3, "linear reduction");
  require(solveQuadratic(0, 0, 3).kind == EquationKind::NoSolution, "nonzero constant");
  require(solveQuadratic(0, 0, 0).kind == EquationKind::InfiniteSolutions, "identity");
  roots = solveQuadratic(1, 1e20, 1);
  require(roots.ok && near(roots.first, -1e20) && near(roots.second / -1e-20, 1),
          "small root survives cancellation");
  for (const double scale : {1e-280, 1e280}) {
    roots = solveQuadratic(scale, -3 * scale, 2 * scale);
    require(roots.ok && near(roots.first, 1) && near(roots.second, 2),
            "common exponent scaling preserves the original roots");
  }
  roots = solveQuadratic(1, 2, std::nextafter(1., 2.));
  require(roots.ok && roots.kind == EquationKind::Complex && roots.imaginary > 0,
          "small negative discriminant stays negative");
  require(!solveQuadratic(1, std::numeric_limits<double>::infinity(), 2).ok,
          "reject nonfinite coefficient");
  require(!solveQuadratic(std::numeric_limits<double>::denorm_min(), 1, 0).ok,
          "report a root beyond double range");
}

int main() {
  value("2+3*4", 14); value("(2+3)*4", 20); value("2^3^2", 512);
  value("-2^2", -4); value("(-2)^2", 4); value("2^-3", 0.125);
  value("2x+3(x+1)", 18, 3); value("(x+1)(x-1)", 8, 3);
  value("2pi", 2 * inkMath::pi); value("2e", 2 * std::exp(1.0));
  value("1e-3+2E2", 200.001); value(".5+2.", 2.5);
  value("sin(pi/2)+cos(0)", 2); value("tan(pi/4)", 1);
  value("sin(30)", 0.5, 0, inkMath::AngleMode::Degrees);
  value("asin(0.5)", 30, 0, inkMath::AngleMode::Degrees);
  value("acos(0)", 90, 0, inkMath::AngleMode::Degrees);
  value("atan(1)", 45, 0, inkMath::AngleMode::Degrees);
  value("atan2(1,-1)", 135, 0, inkMath::AngleMode::Degrees);
  value("sinh(0)+cosh(0)+tanh(0)", 1); value("asinh(0)+acosh(1)+atanh(0)", 0);
  value("sqrt(9)+cbrt(-8)+abs(-4)", 5);
  value("ln(e)+log(100)+log10(1000)+log2(8)+log(8,2)", 12);
  value("floor(-1.2)+ceil(1.2)+round(1.5)+trunc(-1.9)", 1);
  value("0!+5!+factorial(4)", 145); value("-3!", -6);
  value("ncr(10,3)+npr(5,2)", 140);
  value("min(3,2)+max(4,6)+pow(2,3)+hypot(3,4)", 21);
  value("10%3", 1); value("10 mod 3", 1); value("10 mod (3)", 1);
  value("10 mod (min(3,4))", 1); value("2mod(3,2)", 2);
  value("Ans*2", 14, 0, inkMath::AngleMode::Radians, 7);
  require(compile("x+ANS").usesX() && compile("x+ANS").usesAns(), "variables are detected");
  domains(); malformed(); graphs(); quadraticEquations();
  std::cout << "Math parser, scientific functions, graphs and quadratic solver passed.\n";
}
