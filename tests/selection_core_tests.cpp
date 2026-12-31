#include "../selection_core.h"
#include <cstdlib>
#include <iostream>

#define CHECK(...) do { if (!(__VA_ARGS__)) { \
  std::cerr << "FAIL " << __LINE__ << ": " #__VA_ARGS__ "\n"; std::exit(1); } } while (false)
using namespace ink;
using namespace inkSelection;
static Stroke line(Point a, Point b, float width = 2) {
  return {Tool::Line, 0x70123456U, width, {a, b}};
}
static bool equal(float a, float b) { return std::abs(a - b) < .001f; }
static void selectionGeometry() {
  const std::vector<Point> square{{0, 0}, {10, 0}, {10, 10}, {0, 10}};
  const std::vector<Stroke> strokes{
      line({-20, 5}, {20, 5}), // Crosses while both vertices are outside.
      line({2, 2}, {8, 8}),
      line({-10, 13}, {20, 13}, 6), // Thick visible edge touches the lasso.
      line({30, 30}, {40, 40}),
      {Tool::Pencil, 0xffffffffU, 40, {{20, 5, .15f}}},
      {Tool::Pencil, 0xffffffffU, 40, {{20, 5, 1.f}}}};
  CHECK(selectLasso(strokes, square) == std::vector<std::size_t>({0, 1, 2, 5}));
  CHECK(selectLasso({line({0, 0}, {100, 100})},
                     {{0, 80}, {10, 80}, {10, 90}, {0, 90}}).empty());
  CHECK(selectLasso({{Tool::Circle, 0xffffffffU, 2, {{0, 0}, {100, 100}}}},
                     {{45, 45}, {55, 45}, {55, 55}, {45, 55}}).empty());
  CHECK(selectLasso({{Tool::Circle, 0xffffffffU, 2, {{0, 0}, {100, 100}}}},
                     {{95, 45}, {105, 45}, {105, 55}, {95, 55}}).size() == 1);
  auto arrow = line({0, 0}, {100, 0}, 4);
  arrow.tool = Tool::Arrow;
  CHECK(selectLasso({arrow}, {{86, 4}, {90, 4}, {90, 8}, {86, 8}}).size() == 1);
  CHECK(selectLasso(strokes, {}).empty());
  CHECK(selectLasso(strokes, {{0, 0}, {1, 1}}).empty());
  CHECK(selectLasso({{Tool::Pencil, 0xffffffffU, 2, {{50, 49}}}},
                     {{0, 0}, {100, 100}, {0, 100}}).size() == 1);
  const Stroke taper{Tool::Polyline, 0xffffffffU, 40,
                      {{0, 0, .15f}, {100, 0, 1.f}}};
  CHECK(selectLasso({taper}, {{2, 8}, {8, 8}, {8, 12}, {2, 12}}).empty());
  CHECK(selectLasso({taper}, {{90, 14}, {95, 14}, {95, 16}, {90, 16}}).size() == 1);
  const auto box = selectedBounds(strokes, {0, 99});
  CHECK(box.left == -21 && box.right == 21 && box.top == 4 && box.bottom == 6);
  CHECK(extractSelection(strokes, {1, 1, 99}).size() == 1);
  CHECK(deleteSelection(strokes, {1, 1, 99}).size() == strokes.size() - 1);
  const auto recolored = recolorSelection(strokes, {0}, 0xffabcdefU);
  CHECK(recolored[0].color == 0x70abcdefU);
  CHECK(recolored[1].color == strokes[1].color);
}
static void transforms() {
  std::vector<Stroke> strokes{
      {Tool::Pencil, 0x40123456U, 6, {{1, 2, .2f}, {3, 4, .8f}}},
      {Tool::Rectangle, 0x80abcdefU, 2, {{0, 0}, {20, 10}}},
      {Tool::Circle, 0xff123456U, 2, {{0, 0}, {20, 20}}}};
  const auto moved = transformSelection(strokes, {0}, {0, 0}, 5, 7, 2, 0);
  CHECK(equal(moved[0].points[0].x, 7) && equal(moved[0].points[0].y, 11));
  CHECK(moved[0].width == 12 && moved[0].color == strokes[0].color);
  CHECK(moved[0].points[0].pressure == .2f && moved[0].points[1].pressure == .8f);
  CHECK(moved[1].points[0].x == 0 && moved[1].width == 2);
  constexpr float rightAngle = 1.5707963267948966f;
  const auto rotated = transformSelection(strokes, {1}, {10, 5}, 0, 0, 1, rightAngle);
  CHECK(rotated[1].tool == Tool::Polyline && rotated[1].points.size() == 5);
  CHECK(equal(rotated[1].points[0].x, 15) && equal(rotated[1].points[0].y, -5));
  CHECK(rotated[1].color == 0x80abcdefU);
  CHECK(equal(rotated[1].points.front().x, rotated[1].points.back().x));
  const auto circle = transformSelection(strokes, {2}, {0, 0}, 3, 4, 2, rightAngle);
  CHECK(circle[2].tool == Tool::Circle);
  const auto r = bounds(circle[2]);
  CHECK(equal(r.left, -37) && equal(r.right, 3));
  CHECK(equal(r.top, 4) && equal(r.bottom, 44));
  Document d;
  CHECK(d.replace(rotated));
  const auto saved = d.serialize();
  CHECK(saved.find("BZINK 3\n") == 0);
  Document copy;
  CHECK(copy.load(saved) && copy.serialize() == saved);
  CHECK(transformSelection(strokes, {0}, {0, 0}, 0, 0, -1, 0)[0].width == 6);
  CHECK(transformSelection(strokes, {0}, {0, 0}, 0, 0, 100, 0)[0].width == 80);
}
static void boundedLassoWork() {
  std::vector<Point> lasso;
  for (int i = 0; i < 10000; ++i) {
    const double angle = i * 6.283185307179586 / 10000;
    lasso.push_back({float(100 * std::cos(angle)), float(100 * std::sin(angle))});
  }
  std::vector<Stroke> strokes{{Tool::Pencil, 0xffffffffU, 1,
                               std::vector<Point>(300000, {-90, 90})},
                              line({-20, 0}, {20, 0})};
  CHECK(selectLasso(strokes, lasso) == std::vector<std::size_t>({1}));
}
int main() {
  selectionGeometry();
  transforms();
  boundedLassoWork();
  std::cout << "Lasso geometry, selection transforms, and bounded-input tests passed.\n";
}
