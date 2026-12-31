#ifndef PENICILLIN_MATH_CORE_H
#define PENICILLIN_MATH_CORE_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace inkMath {
constexpr double pi = 3.141592653589793238462643383279502884;
constexpr std::size_t maxInputLength = 2048;
constexpr std::size_t maxNodes = 512;
constexpr unsigned maxNesting = 64;
enum class AngleMode { Radians, Degrees };
struct Evaluation {
  bool ok = false;
  double value = 0;
  std::string error;
};

namespace detail {
enum class TokenKind { End, Number, Name, Plus, Minus, Multiply, Divide,
                       Power, Modulo, Factorial, Left, Right, Comma };
struct Token {
  TokenKind kind = TokenKind::End;
  double value = 0;
  std::string name;
};
enum class Op { Number, X, Ans, Add, Subtract, Multiply, Divide, Power,
                Modulo, Negate, Factorial, Function };
enum class Function { Sin, Cos, Tan, Asin, Acos, Atan, Atan2, Sinh, Cosh,
                      Tanh, Asinh, Acosh, Atanh, Sqrt, Cbrt, Abs, Exp,
                      Ln, Log, Log2, Floor, Ceil, Round, Trunc, Fact,
                      Min, Max, Pow, Mod, Hypot, Ncr, Npr };
struct FunctionInfo {
  const char *name;
  Function kind;
  unsigned minArgs, maxArgs;
};
inline const FunctionInfo *findFunction(const std::string &name) {
  static const FunctionInfo functions[] = {
      {"sin",Function::Sin,1,1},{"cos",Function::Cos,1,1},{"tan",Function::Tan,1,1},
      {"asin",Function::Asin,1,1},{"acos",Function::Acos,1,1},{"atan",Function::Atan,1,1},
      {"atan2",Function::Atan2,2,2},{"sinh",Function::Sinh,1,1},{"cosh",Function::Cosh,1,1},
      {"tanh",Function::Tanh,1,1},{"asinh",Function::Asinh,1,1},{"acosh",Function::Acosh,1,1},
      {"atanh",Function::Atanh,1,1},{"sqrt",Function::Sqrt,1,1},{"cbrt",Function::Cbrt,1,1},
      {"abs",Function::Abs,1,1},{"exp",Function::Exp,1,1},{"ln",Function::Ln,1,1},
      {"log",Function::Log,1,2},{"log10",Function::Log,1,1},{"log2",Function::Log2,1,1},
      {"floor",Function::Floor,1,1},{"ceil",Function::Ceil,1,1},{"round",Function::Round,1,1},
      {"trunc",Function::Trunc,1,1},{"fact",Function::Fact,1,1},{"factorial",Function::Fact,1,1},
      {"min",Function::Min,2,2},{"max",Function::Max,2,2},{"pow",Function::Pow,2,2},
      {"mod",Function::Mod,2,2},{"hypot",Function::Hypot,2,2},
      {"ncr",Function::Ncr,2,2},{"npr",Function::Npr,2,2}};
  for (const auto &function : functions)
    if (name == function.name)
      return &function;
  return nullptr;
}
struct Node {
  Op op = Op::Number;
  int left = -1, right = -1;
  double value = 0;
  Function function = Function::Sin;
};
inline bool digit(char c) { return c >= '0' && c <= '9'; }
inline bool letter(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}
inline bool tokenize(const std::string &text, std::vector<Token> &tokens,
                     std::string &error) {
  if (text.empty() || text.size() > maxInputLength) {
    error = "Enter an expression of 1 to 2048 characters.";
    return false;
  }
  std::size_t i = 0;
  while (i < text.size()) {
    const char c = text[i];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { ++i; continue; }
    Token token;
    if (digit(c) || c == '.') {
      const std::size_t start = i;
      bool hasDigit = false;
      while (i < text.size() && digit(text[i])) { ++i; hasDigit = true; }
      if (i < text.size() && text[i] == '.') {
        ++i;
        while (i < text.size() && digit(text[i])) { ++i; hasDigit = true; }
      }
      if (!hasDigit) { error = "A decimal point needs a number."; return false; }
      if (i < text.size() && text[i] == '.') {
        error = "A number cannot contain more than one decimal point."; return false;
      }
      if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
        std::size_t exponent = i + 1;
        if (exponent < text.size() && (text[exponent] == '+' || text[exponent] == '-'))
          ++exponent;
        if (exponent < text.size() && digit(text[exponent])) {
          i = exponent + 1;
          while (i < text.size() && digit(text[i])) ++i;
        }
      }
      std::istringstream number(text.substr(start, i - start));
      number.imbue(std::locale::classic());
      if (!(number >> token.value) || !std::isfinite(token.value)) {
        error = "That number is outside the supported finite range.";
        return false;
      }
      token.kind = TokenKind::Number;
    } else if (letter(c) || c == '_') {
      token.kind = TokenKind::Name;
      while (i < text.size() && (letter(text[i]) || digit(text[i]) || text[i] == '_')) {
        char value = text[i++];
        if (value >= 'A' && value <= 'Z') value = static_cast<char>(value - 'A' + 'a');
        token.name += value;
      }
    } else {
      ++i;
      switch (c) {
      case '+': token.kind = TokenKind::Plus; break;
      case '-': token.kind = TokenKind::Minus; break;
      case '*': token.kind = TokenKind::Multiply; break;
      case '/': token.kind = TokenKind::Divide; break;
      case '^': token.kind = TokenKind::Power; break;
      case '%': token.kind = TokenKind::Modulo; break;
      case '!': token.kind = TokenKind::Factorial; break;
      case '(': token.kind = TokenKind::Left; break;
      case ')': token.kind = TokenKind::Right; break;
      case ',': token.kind = TokenKind::Comma; break;
      default: error = "Unsupported character. Use numbers, operators and named functions."; return false;
      }
    }
    tokens.push_back(std::move(token));
    if (tokens.size() > maxNodes) {
      error = "Expression is too complex (maximum 512 tokens).";
      return false;
    }
  }
  tokens.push_back({});
  return true;
}

class Parser {
public:
  std::vector<Node> nodes;
  std::string error;
  bool hasX = false, hasAns = false;
  explicit Parser(const std::vector<Token> &tokens) : tokens_(tokens) {}
  bool run() {
    const int root = sum();
    if (error.empty() && peek().kind != TokenKind::End)
      error = "Unexpected token or missing operator/parenthesis.";
    return error.empty() && root >= 0;
  }
private:
  const std::vector<Token> &tokens_;
  std::size_t position_ = 0;
  unsigned nesting_ = 0;
  const Token &peek() const { return tokens_[position_]; }
  bool accept(TokenKind kind) {
    if (peek().kind != kind) return false;
    ++position_; return true;
  }
  bool infixMod() const {
    if (peek().kind != TokenKind::Name || peek().name != "mod") return false;
    if (tokens_[position_ + 1].kind != TokenKind::Left) return true;
    unsigned depth = 0;
    for (std::size_t i = position_ + 1; i < tokens_.size(); ++i) {
      if (tokens_[i].kind == TokenKind::Left) ++depth;
      else if (tokens_[i].kind == TokenKind::Right) {
        if (--depth == 0) return true;
      } else if (tokens_[i].kind == TokenKind::Comma && depth == 1) return false;
    }
    return true;
  }
  int add(Op op, int left = -1, int right = -1, double value = 0,
          Function function = Function::Sin) {
    if (!error.empty()) return -1;
    if (nodes.size() >= maxNodes) {
      error = "Expression is too complex (maximum 512 operations).";
      return -1;
    }
    nodes.push_back({op, left, right, value, function});
    return static_cast<int>(nodes.size() - 1);
  }
  int sum() {
    int left = product();
    while (error.empty()) {
      if (accept(TokenKind::Plus)) left = add(Op::Add, left, product());
      else if (accept(TokenKind::Minus)) left = add(Op::Subtract, left, product());
      else break;
    }
    return left;
  }
  int product() {
    int left = unary();
    while (error.empty()) {
      if (accept(TokenKind::Multiply)) left = add(Op::Multiply, left, unary());
      else if (accept(TokenKind::Divide)) left = add(Op::Divide, left, unary());
      else if (accept(TokenKind::Modulo)) left = add(Op::Modulo, left, unary());
      else if (infixMod()) {
        ++position_; left = add(Op::Modulo, left, unary());
      } else if (peek().kind == TokenKind::Number || peek().kind == TokenKind::Name ||
                 peek().kind == TokenKind::Left) {
        if (peek().kind == TokenKind::Number && position_ > 0 &&
            tokens_[position_ - 1].kind == TokenKind::Number) {
          error = "Use an operator between separate numbers."; break;
        }
        left = add(Op::Multiply, left, unary());
      } else break;
    }
    return left;
  }
  int unary() {
    if (++nesting_ > maxNesting) {
      --nesting_; error = "Expression is nested too deeply (maximum 64)."; return -1;
    }
    int result = -1;
    if (accept(TokenKind::Plus)) result = unary();
    else if (accept(TokenKind::Minus)) result = add(Op::Negate, unary());
    else {
      result = primary();
      while (error.empty() && accept(TokenKind::Factorial)) result = add(Op::Factorial, result);
      if (error.empty() && accept(TokenKind::Power)) result = add(Op::Power, result, unary());
    }
    --nesting_;
    return result;
  }
  int primary() {
    if (!error.empty()) return -1;
    if (peek().kind == TokenKind::Number) {
      const double value = peek().value; ++position_; return add(Op::Number, -1, -1, value);
    }
    if (accept(TokenKind::Left)) {
      const int value = sum();
      if (!accept(TokenKind::Right) && error.empty()) error = "Missing closing parenthesis.";
      return value;
    }
    if (peek().kind == TokenKind::Name) {
      const std::string name = peek().name; ++position_;
      if (name == "x") { hasX = true; return add(Op::X); }
      if (name == "ans") { hasAns = true; return add(Op::Ans); }
      if (name == "pi") return add(Op::Number, -1, -1, pi);
      if (name == "tau") return add(Op::Number, -1, -1, 2 * pi);
      if (name == "e") return add(Op::Number, -1, -1, std::exp(1.0));
      const FunctionInfo *function = findFunction(name);
      if (!function) { error = "Unknown name: " + name + "."; return -1; }
      if (!accept(TokenKind::Left)) { error = "Use parentheses after " + name + "."; return -1; }
      const int left = sum();
      int right = -1;
      unsigned arguments = 1;
      if (accept(TokenKind::Comma)) { right = sum(); arguments = 2; }
      if (!accept(TokenKind::Right) && error.empty()) error = "Missing closing parenthesis or too many arguments.";
      if (error.empty() && (arguments < function->minArgs || arguments > function->maxArgs))
        error = "Wrong number of arguments for " + name + ".";
      return add(Op::Function, left, right, 0, function->kind);
    }
    error = "Expected a number, variable, function or parenthesis.";
    return -1;
  }
};

inline bool factorial(double value, double &result, std::string &error) {
  if (value < 0 || value > 170 || std::floor(value) != value) {
    error = "Factorial requires an integer from 0 to 170."; return false;
  }
  result = 1;
  for (unsigned i = 2; i <= static_cast<unsigned>(value); ++i) result *= i;
  return true;
}
inline double applyFunction(Function function, double a, double b, bool two,
                            AngleMode mode, std::string &error) {
  const double angle = mode == AngleMode::Degrees ? a * (pi / 180) : a;
  const double inverse = mode == AngleMode::Degrees ? 180 / pi : 1;
  switch (function) {
  case Function::Sin: return std::sin(angle);
  case Function::Cos: return std::cos(angle);
  case Function::Tan:
    if (std::abs(std::cos(angle)) < 1e-14) { error = "Tangent is undefined at this angle."; return 0; }
    return std::tan(angle);
  case Function::Asin:
    if (std::abs(a) > 1) { error = "asin requires a value from -1 to 1."; return 0; }
    return std::asin(a) * inverse;
  case Function::Acos:
    if (std::abs(a) > 1) { error = "acos requires a value from -1 to 1."; return 0; }
    return std::acos(a) * inverse;
  case Function::Atan: return std::atan(a) * inverse;
  case Function::Atan2:
    if (a == 0 && b == 0) { error = "atan2(0,0) is undefined."; return 0; }
    return std::atan2(a, b) * inverse;
  case Function::Sinh: return std::sinh(a);
  case Function::Cosh: return std::cosh(a);
  case Function::Tanh: return std::tanh(a);
  case Function::Asinh: return std::asinh(a);
  case Function::Acosh:
    if (a < 1) { error = "acosh requires a value >= 1."; return 0; }
    return std::acosh(a);
  case Function::Atanh:
    if (std::abs(a) >= 1) { error = "atanh requires a value strictly between -1 and 1."; return 0; }
    return std::atanh(a);
  case Function::Sqrt:
    if (a < 0) { error = "Square root requires a value >= 0."; return 0; }
    return std::sqrt(a);
  case Function::Cbrt: return std::cbrt(a);
  case Function::Abs: return std::abs(a);
  case Function::Exp: return std::exp(a);
  case Function::Ln:
    if (a <= 0) { error = "ln requires a positive value."; return 0; }
    return std::log(a);
  case Function::Log:
    if (a <= 0 || (two && (b <= 0 || b == 1))) {
      error = "Logarithm needs a positive value and a positive base other than 1."; return 0;
    }
    return two ? std::log(a) / std::log(b) : std::log10(a);
  case Function::Log2:
    if (a <= 0) { error = "log2 requires a positive value."; return 0; }
    return std::log2(a);
  case Function::Floor: return std::floor(a);
  case Function::Ceil: return std::ceil(a);
  case Function::Round: return std::round(a);
  case Function::Trunc: return std::trunc(a);
  case Function::Fact: { double result = 0; factorial(a, result, error); return result; }
  case Function::Min: return std::min(a, b);
  case Function::Max: return std::max(a, b);
  case Function::Pow:
    if (a == 0 && b <= 0) { error = "Zero cannot be raised to a zero or negative power."; return 0; }
    return std::pow(a, b);
  case Function::Mod:
    if (b == 0) { error = "Remainder by zero is undefined."; return 0; }
    return std::fmod(a, b);
  case Function::Hypot: return std::hypot(a, b);
  case Function::Ncr:
  case Function::Npr: {
    if (a < 0 || a > 170 || b < 0 || b > a || std::floor(a) != a || std::floor(b) != b) {
      error = "nCr/nPr require integers 0 <= r <= n <= 170."; return 0;
    }
    const unsigned n = static_cast<unsigned>(a);
    unsigned r = static_cast<unsigned>(b);
    if (function == Function::Ncr) r = std::min(r, n - r);
    double result = 1;
    for (unsigned i = 1; i <= r; ++i) {
      result *= n - i + 1;
      if (function == Function::Ncr) result /= i;
    }
    return result;
  }
  }
  error = "Unsupported function."; return 0;
}
} // namespace detail

class Expression {
public:
  bool parse(const std::string &text, std::string &error) {
    error.clear();
    std::vector<detail::Token> tokens;
    if (!detail::tokenize(text, tokens, error)) return false;
    detail::Parser parser(tokens);
    if (!parser.run()) { error = parser.error; return false; }
    nodes_ = std::move(parser.nodes);
    hasX_ = parser.hasX; hasAns_ = parser.hasAns;
    return true;
  }
  bool usesX() const { return hasX_; }
  bool usesAns() const { return hasAns_; }
  std::size_t operationCount() const { return nodes_.size(); }
  Evaluation evaluate(double x = 0, AngleMode mode = AngleMode::Radians,
                      double ans = 0) const {
    if (nodes_.empty()) return {false, 0, "No expression has been compiled."};
    if (!std::isfinite(x) || !std::isfinite(ans))
      return {false, 0, "Variables must be finite numbers."};
    std::vector<double> values;
    values.reserve(nodes_.size());
    std::string error;
    for (const auto &node : nodes_) {
      const double a = node.left < 0 ? 0 : values[static_cast<std::size_t>(node.left)];
      const double b = node.right < 0 ? 0 : values[static_cast<std::size_t>(node.right)];
      double value = 0;
      switch (node.op) {
      case detail::Op::Number: value = node.value; break;
      case detail::Op::X: value = x; break;
      case detail::Op::Ans: value = ans; break;
      case detail::Op::Add: value = a + b; break;
      case detail::Op::Subtract: value = a - b; break;
      case detail::Op::Multiply: value = a * b; break;
      case detail::Op::Divide:
        if (b == 0) error = "Division by zero is undefined.";
        else value = a / b;
        break;
      case detail::Op::Power: value = detail::applyFunction(detail::Function::Pow, a, b, true, mode, error); break;
      case detail::Op::Modulo: value = detail::applyFunction(detail::Function::Mod, a, b, true, mode, error); break;
      case detail::Op::Negate: value = -a; break;
      case detail::Op::Factorial: detail::factorial(a, value, error); break;
      case detail::Op::Function:
        value = detail::applyFunction(node.function, a, b, node.right >= 0, mode, error); break;
      }
      if (!error.empty()) return {false, 0, error};
      if (!std::isfinite(value))
        return {false, 0, "Result is undefined or outside the finite numeric range."};
      values.push_back(value);
    }
    return {true, values.back(), ""};
  }
private:
  std::vector<detail::Node> nodes_;
  bool hasX_ = false, hasAns_ = false;
};

inline std::string formatNumber(double value) {
  if (!std::isfinite(value)) return "Error";
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::setprecision(15) << (value == 0 ? 0 : value);
  return out.str();
}

struct PlotPoint { double x, y; }; // Normalized screen coordinates, each in [0,1].
struct PlotOptions {
  double xmin = -5, xmax = 5, ymin = -5, ymax = 25;
  bool automaticY = true;
  AngleMode mode = AngleMode::Radians;
  double ans = 0;
  std::size_t samples = 801;
};
struct Plot {
  bool ok = false;
  double ymin = 0, ymax = 0;
  std::vector<std::vector<PlotPoint>> paths;
  std::string error;
};
constexpr std::size_t maxPlotEvaluations = 20000;
constexpr std::size_t maxPlotPoints = 16000;
namespace detail {
struct Sample { double x = 0, y = 0; bool valid = false; };
class PlotBuilder {
public:
  PlotBuilder(const Expression &expression, const PlotOptions &options)
      : expression_(expression), options_(options) {}
  Plot run() {
    if (!std::isfinite(options_.xmin) || !std::isfinite(options_.xmax) ||
        !(options_.xmax > options_.xmin) || !std::isfinite(options_.xmax - options_.xmin)) {
      output_.error = "X maximum must be greater than X minimum, with a finite span."; return output_;
    }
    if (options_.samples < 129 || options_.samples > 2049 || !std::isfinite(options_.ans)) {
      output_.error = "Graph sampling settings are outside the supported limits."; return output_;
    }
    xspan_ = options_.xmax - options_.xmin;
    std::vector<Sample> samples;
    std::vector<double> values;
    samples.reserve(options_.samples);
    for (std::size_t i = 0; i < options_.samples; ++i) {
      const double x = options_.xmin + xspan_ * (static_cast<double>(i) / (options_.samples - 1));
      samples.push_back(sample(x));
      if (samples.back().valid) values.push_back(samples.back().y);
    }
    if (values.size() < 2) { output_.error = "The expression has too few finite values in this X range."; return output_; }
    output_.ymin = options_.ymin; output_.ymax = options_.ymax;
    if (options_.automaticY) {
      std::sort(values.begin(), values.end());
      // Trim extreme samples near poles. This changes only the view, not data.
      double low = std::min(0.0, values[(values.size() - 1) / 50]);
      double high = std::max(0.0, values[(values.size() - 1) * 49 / 50]);
      if (high == low) { low -= 1; high += 1; }
      const double pad = (high - low) * 0.06;
      output_.ymin = low - pad; output_.ymax = high + pad;
    }
    yspan_ = output_.ymax - output_.ymin;
    if (!std::isfinite(output_.ymin) || !std::isfinite(output_.ymax) ||
        !std::isfinite(yspan_) || !(yspan_ > 0)) {
      output_.error = "Y maximum must be greater than Y minimum, with a finite span."; return output_;
    }
    for (std::size_t i = 1; i < samples.size() && output_.error.empty(); ++i)
      segment(samples[i - 1], samples[i], 0);
    flush();
    if (!output_.error.empty()) { output_.paths.clear(); return output_; }
    if (output_.paths.empty()) { output_.error = "No curve is visible in these ranges."; return output_; }
    output_.ok = true;
    return output_;
  }
private:
  const Expression &expression_;
  const PlotOptions &options_;
  Plot output_;
  double xspan_ = 0, yspan_ = 0;
  std::size_t evaluations_ = 0, points_ = 0;
  std::vector<PlotPoint> path_;
  Sample sample(double x) {
    if (++evaluations_ > maxPlotEvaluations) {
      output_.error = "Graph is too complex. Narrow its range or simplify the expression.";
      return {x, 0, false};
    }
    const auto value = expression_.evaluate(x, options_.mode, options_.ans);
    return {x, value.value, value.ok};
  }
  void flush() {
    if (path_.size() >= 2) output_.paths.push_back(std::move(path_));
    path_.clear();
    if (output_.paths.size() > 1024)
      output_.error = "Graph has too many separate pieces. Narrow its range.";
  }
  void append(PlotPoint a, PlotPoint b) {
    if (!path_.empty() && (std::abs(path_.back().x - a.x) > 1e-10 ||
                           std::abs(path_.back().y - a.y) > 1e-10)) flush();
    if (path_.empty()) { path_.push_back(a); ++points_; }
    path_.push_back(b); ++points_;
    if (points_ > maxPlotPoints)
      output_.error = "Graph has too many points. Narrow its range.";
  }
  void clipped(const Sample &a, const Sample &b) {
    const double ya = (a.y - output_.ymin) / yspan_;
    const double yb = (b.y - output_.ymin) / yspan_;
    if (!std::isfinite(ya) || !std::isfinite(yb)) { flush(); return; }
    if ((ya < 0 && yb < 0) || (ya > 1 && yb > 1)) { flush(); return; }
    const double dy = yb - ya;
    double start = 0, end = 1;
    if (dy != 0) {
      const double at0 = -ya / dy, at1 = (1 - ya) / dy;
      start = std::max(start, std::min(at0, at1));
      end = std::min(end, std::max(at0, at1));
    }
    if (start > end || !std::isfinite(dy)) { flush(); return; }
    const double xa = (a.x - options_.xmin) / xspan_;
    const double xb = (b.x - options_.xmin) / xspan_;
    auto point = [&](double t) {
      return PlotPoint{std::clamp(xa + (xb - xa) * t, 0.0, 1.0),
                       std::clamp(1 - (ya + dy * t), 0.0, 1.0)};
    };
    append(point(start), point(end));
  }
  void segment(const Sample &a, const Sample &b, unsigned depth) {
    if (!output_.error.empty()) return;
    const Sample mid = sample(a.x + (b.x - a.x) * 0.5);
    if (!output_.error.empty()) return;
    const bool allValid = a.valid && b.valid && mid.valid;
    if (!allValid) {
      if (depth < 8 && (a.valid || b.valid || mid.valid)) {
        segment(a, mid, depth + 1); segment(mid, b, depth + 1);
      } else flush();
      return;
    }
    const double curvature = std::abs(mid.y / yspan_ -
                                      (a.y / yspan_ * 0.5 + b.y / yspan_ * 0.5));
    // Off-screen pieces on the same side cannot contribute a visible segment.
    if ((a.y < output_.ymin && b.y < output_.ymin && mid.y < output_.ymin) ||
        (a.y > output_.ymax && b.y > output_.ymax && mid.y > output_.ymax)) {
      flush(); return;
    }
    if (!std::isfinite(curvature) || curvature > 0.0025) {
      if (depth < 8) { segment(a, mid, depth + 1); segment(mid, b, depth + 1); }
      else flush(); // A pole/domain edge must never become a joining vertical line.
      return;
    }
    clipped(a, b);
  }
};
} // namespace detail

enum class EquationKind { TwoReal, RepeatedReal, Complex, Linear, NoSolution, InfiniteSolutions };
struct EquationResult {
  bool ok = false;
  EquationKind kind = EquationKind::NoSolution;
  double first = 0, second = 0, imaginary = 0;
  std::string error;
};

// Powers of two keep intermediate products inside the double exponent range,
// even when b*b or 4*a*c would overflow/underflow. No near-zero threshold changes
// the equation's degree or turns a small negative discriminant into a real root.
inline EquationResult solveQuadratic(double a, double b, double c) {
  EquationResult result;
  auto fail = [&]() {
    result.ok = false;
    result.error = "A root is outside the supported numeric range. Rescale or simplify the equation.";
    return result;
  };
  if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c)) {
    result.error = "Coefficients must be finite real numbers."; return result;
  }
  auto divide = [](double numerator, int ne, double denominator, int de) {
    return std::scalbn(numerator / denominator, ne - de);
  };
  auto representable = [](double value, bool nonzero) {
    return std::isfinite(value) && (!nonzero || value != 0);
  };
  int ae = 0, be = 0, ce = 0;
  const double am = std::frexp(a, &ae), bm = std::frexp(b, &be), cm = std::frexp(c, &ce);
  result.ok = true;
  if (a == 0) {
    if (b == 0) {
      result.kind = c == 0 ? EquationKind::InfiniteSolutions : EquationKind::NoSolution;
    } else {
      result.kind = EquationKind::Linear;
      result.first = divide(-cm, ce, bm, be);
      if (!representable(result.first, c != 0)) return fail();
    }
    return result;
  }
  if (c == 0) {
    result.kind = b == 0 ? EquationKind::RepeatedReal : EquationKind::TwoReal;
    result.second = divide(-bm, be, am, ae);
    if (!representable(result.second, b != 0)) return fail();
    if (result.first > result.second) std::swap(result.first, result.second);
    return result;
  }
  const int acExponent = ae + ce + 2;
  const int exponent = b == 0 ? acExponent : std::max(2 * be, acExponent);
  const double left = std::scalbn(bm, 2 * be - exponent);
  const double right = std::scalbn(am, acExponent - exponent);
  const double ac = right * cm;
  // Difference of products, including the product-rounding correction.
  const double discriminant = std::fma(left, bm, -ac) - std::fma(right, cm, -ac);
  if (discriminant == 0) {
    result.kind = EquationKind::RepeatedReal;
    result.first = result.second = divide(-bm, be, am, ae + 1);
    if (!representable(result.first, b != 0)) return fail();
    return result;
  }
  int rootExponent = 0;
  double rootMantissa = std::frexp(std::abs(discriminant), &rootExponent);
  rootExponent += exponent;
  if (rootExponent % 2 != 0) { rootMantissa *= 2; --rootExponent; }
  rootMantissa = std::sqrt(rootMantissa); rootExponent /= 2;
  if (discriminant < 0) {
    result.kind = EquationKind::Complex;
    result.first = result.second = divide(-bm, be, am, ae + 1);
    result.imaginary = divide(rootMantissa, rootExponent, std::abs(am), ae + 1);
    if (!representable(result.first, b != 0) || !representable(result.imaginary, true)) return fail();
  } else {
    result.kind = EquationKind::TwoReal;
    const int qe = b == 0 ? rootExponent : std::max(be, rootExponent);
    const double qm = -.5 * (std::scalbn(bm, be - qe) +
        std::copysign(std::scalbn(rootMantissa, rootExponent - qe), b));
    result.first = divide(qm, qe, am, ae);
    result.second = divide(cm, ce, qm, qe);
    if (!representable(result.first, true) || !representable(result.second, true)) return fail();
    if (result.first > result.second) std::swap(result.first, result.second);
  }
  return result;
}

inline std::string formatEquationResult(const EquationResult &result) {
  if (!result.ok) return result.error;
  switch (result.kind) {
  case EquationKind::TwoReal:
    return "Two real roots\r\nx1 = " + formatNumber(result.first) + "\r\nx2 = " + formatNumber(result.second);
  case EquationKind::RepeatedReal:
    return "Repeated real root\r\nx1 = x2 = " + formatNumber(result.first);
  case EquationKind::Complex: {
    const std::string real = formatNumber(result.first), imaginary = formatNumber(result.imaginary);
    return "Complex conjugate roots\r\nx1 = " + real + " + " + imaginary + " i\r\nx2 = " + real + " - " + imaginary + " i";
  }
  case EquationKind::Linear: return "Linear equation (a = 0)\r\nx = " + formatNumber(result.first);
  case EquationKind::NoSolution: return "No solution\r\nThe equation is a nonzero constant equal to zero.";
  case EquationKind::InfiniteSolutions: return "Infinitely many solutions\r\nThe equation is 0 = 0.";
  }
  return "";
}

inline Plot sampleGraph(const Expression &expression, const PlotOptions &options = {}) {
  return detail::PlotBuilder(expression, options).run();
}
} // namespace inkMath
#endif
