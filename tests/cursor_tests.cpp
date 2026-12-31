#include "../cursor_spec.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << "FAIL " << __LINE__ << ": " #x "\n";                        \
      std::exit(1);                                                            \
    }                                                                          \
  } while (false)
using inkCursor::forTool;
using inkCursor::Kind;
using inkCursor::metrics;

static_assert(forTool(ink::Tool::Mouse) == Kind::Arrow,
              "Mouse uses system arrow");
static_assert(metrics(144).size == 60, "DPI sizing is constexpr");
static_assert(metrics(144).hotX == 9, "DPI hotspot is constexpr");

int main() {
  CHECK(forTool(ink::Tool::Mouse) == Kind::Arrow);
  CHECK(forTool(ink::Tool::Pencil) == Kind::Pencil);
  CHECK(forTool(ink::Tool::Eraser) == Kind::Eraser);
  CHECK(forTool(ink::Tool::Line) == Kind::Line);
  CHECK(forTool(ink::Tool::Circle) == Kind::Circle);
  CHECK(forTool(ink::Tool::Square) == Kind::Square);
  CHECK(forTool(ink::Tool::Rectangle) == Kind::Rectangle);
  CHECK(forTool(static_cast<ink::Tool>(-1)) == Kind::Arrow);
  CHECK(forTool(static_cast<ink::Tool>(3)) == Kind::Arrow);
  CHECK(forTool(static_cast<ink::Tool>(999)) == Kind::Arrow);
  struct Expected {
    unsigned dpi;
    int size, hot;
    float scale;
  };
  for (const Expected e :
       {Expected{96, 40, 6, 1},
        {144, 60, 9, 1.5f},
        {192, 80, 12, 2},
        {384, 160, 24, 4},
        {0, 40, 6, 1},
        {95, 40, 6, 1},
        {385, 160, 24, 4},
        {std::numeric_limits<unsigned>::max(), 160, 24, 4}}) {
    const auto m = metrics(e.dpi);
    CHECK(m.size == e.size);
    CHECK(m.hotX == e.hot);
    CHECK(m.hotY == e.hot);
    CHECK(m.scale == e.scale);
    CHECK(m.hotX >= 0 && m.hotX < m.size && m.hotY >= 0 && m.hotY < m.size);
  }
  for (unsigned dpi = 96; dpi <= 384; ++dpi) {
    const auto m = metrics(dpi);
    CHECK(m.size == int(std::lround(40.0 * dpi / 96.0)));
    CHECK(m.hotX == int(std::lround(6.0 * dpi / 96.0)));
    CHECK(m.hotX == m.hotY);
    CHECK(m.hotX >= 0 && m.hotX < m.size);
    CHECK(std::abs(m.scale - float(dpi) / 96.0f) < 0.00001f);
  }
  std::cout << "All cursor mapping and DPI geometry tests passed.\n";
}
