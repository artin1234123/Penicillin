#include "../selection_core.h"
#include <cstdlib>
#include <iostream>

#define CHECK(...) do { if (!(__VA_ARGS__)) { \
  std::cerr << "FAIL " << __LINE__ << ": " #__VA_ARGS__ "\n"; std::exit(1); } } while (false)
using namespace ink;
static Stroke line() { return {Tool::Line, 0x70123456U, 4, {{20, 50}, {220, 50}}}; }
static void persistence() {
  Document d;
  for (int pattern = 0; pattern <= int(LinePattern::Wave); ++pattern) {
    Stroke s{Tool::Pencil, 0x40123456U, 12, {{10, 10, .35f}, {90, 50, 1.f}}};
    s.style.pattern = LinePattern(pattern);
    s.style.start = EndMarker::Square;
    s.style.end = EndMarker::ReverseOpen;
    s.style.nib = Nib::Flat;
    s.style.nibAngle = 127.5f;
    CHECK(d.commit(s));
  }
  for (int marker = 0; marker <= int(EndMarker::Circle); ++marker) {
    auto s = line();
    s.style.start = EndMarker(marker);
    s.style.end = EndMarker(marker);
    CHECK(d.commit(s));
  }
  const auto text = d.serialize();
  CHECK(text.find("BZINK 4\n") == 0);
  Document copy;
  CHECK(copy.load(text));
  CHECK(copy.serialize() == text);
  CHECK(copy.strokes[0].style.nibAngle == 127.5f);
  CHECK(copy.strokes[0].points[0].pressure == .35f);
  copy.resetHistory();
  const auto valid = copy.serialize();
  const char *invalidHeaders[] = {"7 0 0 0 45", "-1 0 0 0 45",
      "0 -1 0 0 45", "0 13 0 0 45", "0 0 13 0 45", "0 0 -1 0 45",
      "0 0 0 -1 45", "0 0 0 2 45", "0 0 0 0 -0.1", "0 0 0 0 180.1",
      "0 0 0 0 nan", "0 0 0 0 inf", "0 0 0"};
  for (const auto header : invalidHeaders) {
    const auto bad = std::string("BZINK 4\n1\n6 4294967295 4 2 ") + header +
        "\n10 10 1\n100 10 1\n";
    CHECK(!copy.load(bad));
    CHECK(copy.serialize() == valid && !copy.canUndo());
  }
  auto bad = line();
  bad.style.pattern = LinePattern(99);
  CHECK(!copy.commit(bad));
  CHECK(!copy.replace({bad}));
  CHECK(!copy.append({bad}));
  CHECK(copy.serialize() == valid && !copy.canUndo());
  for (const auto legacy : {"BZINK 1\n1\n1 4294967295 4 1\n10 10\n",
                            "BZINK 2\n1\n12 4294967295 4 2\n10 10\n20 20\n",
                            "BZINK 3\n1\n15 4294967295 4 2\n10 10 0.5\n20 20 1\n"}) {
    CHECK(copy.load(legacy));
    CHECK(hasDefaultStyle(copy.strokes[0]));
    CHECK(copy.serialize().find("BZINK 4\n") != 0);
  }
  CHECK(effectiveStartMarker(copy.strokes[0]) == EndMarker::None);
  auto arrow = line(); arrow.tool = Tool::Arrow;
  CHECK(effectiveEndMarker(arrow) == EndMarker::Open);
  arrow.style.end = EndMarker::None;
  CHECK(effectiveEndMarker(arrow) == EndMarker::None);
}
static void visibleGeometryAndSelection() {
  auto dash = line(); dash.style.pattern = LinePattern::Dash;
  CHECK(hitTest(dash, {28, 50}, 0));
  CHECK(!hitTest(dash, {40, 50}, 0));
  CHECK(inkSelection::selectLasso({dash}, {{39, 49}, {41, 49}, {41, 51}, {39, 51}}).empty());
  CHECK(inkSelection::selectLasso({dash}, {{27, 49}, {29, 49}, {29, 51}, {27, 51}}).size() == 1);
  auto marker = line(); marker.style.end = EndMarker::Circle;
  CHECK(bounds(marker).right > 225);
  CHECK(inkSelection::selectLasso({marker}, {{222, 53}, {224, 53}, {224, 55}, {222, 55}}).size() == 1);
  marker.style.end = EndMarker::ReverseTriangle;
  CHECK(hitTest(marker, {230, 50}, 0));
  auto flat = line(); flat.style.nib = Nib::Flat; flat.style.nibAngle = 0; flat.width = 20;
  CHECK(hitTest(flat, {100, 51}, 0));
  CHECK(!hitTest(flat, {100, 55}, 0));
  CHECK(inkSelection::selectLasso({flat}, {{99, 54}, {101, 54}, {101, 56}, {99, 56}}).empty());
  Stroke pen{Tool::Pencil, 0x50123456U, 10, {{10, 20, .2f}, {30, 40, .8f}}};
  pen.style.nib = Nib::Flat;
  pen.style.nibAngle = 45;
  pen.style.pattern = LinePattern::DashDot;
  pen.style.end = EndMarker::Square;
  const auto rotated = inkSelection::transformSelection({pen}, {0}, {0, 0}, 3, 4, 2, 1.57079632679f);
  CHECK(std::abs(rotated[0].style.nibAngle - 135) < .001f);
  CHECK(rotated[0].style.pattern == LinePattern::DashDot && rotated[0].style.end == EndMarker::Square);
  CHECK(rotated[0].points[0].pressure == .2f && rotated[0].color == pen.color);
  CHECK(rotated[0].width == 20);
  const auto recolored = inkSelection::recolorSelection(rotated, {0}, 0xffabcdefU);
  CHECK(recolored[0].color == 0x50abcdefU && recolored[0].style.nibAngle == rotated[0].style.nibAngle);
  Document d;
  CHECK(d.replace(recolored));
  Document copy;
  CHECK(copy.load(d.serialize()) && copy.serialize() == d.serialize());
  Stroke rect{Tool::Rectangle, 0xffffffffU, 4, {{0, 0}, {20, 10}}};
  rect.style.end = EndMarker::Circle;
  const auto turned = inkSelection::transformSelection({rect}, {0}, {10, 5}, 0, 0, 1, 1.57079632679f);
  CHECK(turned[0].tool == Tool::Polyline);
  CHECK(std::abs(turned[0].points[0].x - 15) < .001f);
  CHECK(std::abs(turned[0].points[0].y + 5) < .001f);
  CHECK(turned[0].style.end == EndMarker::Circle);
}
int main() {
  persistence();
  visibleGeometryAndSelection();
  std::cout << "Stroke style persistence, legacy loading, visible geometry and transforms passed.\n";
}
