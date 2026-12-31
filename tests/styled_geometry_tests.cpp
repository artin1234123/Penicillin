#include "../core.h"
#include "../selection_core.h"
#include <cstdlib>
#include <iostream>

#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; std::exit(1); } } while (false)
using namespace ink;
static Stroke line(float length = 100, float width = 4) {
  return {Tool::Line, 0x70123456, width, {{0,0}, {length,0}}};
}
static std::size_t countPrimitives(const Stroke &s) {
  std::size_t count = 0;
  CHECK(forEachStyledPrimitive(s, [&](const InkPrimitive &primitive) {
    ++count; CHECK(count <= maxStyledPrimitives);
    const auto r = primitiveBounds(primitive);
    CHECK(std::isfinite(r.left) && std::isfinite(r.top) && std::isfinite(r.right) && std::isfinite(r.bottom));
    return true;
  }));
  return count;
}
static void ordinaryStyles() {
  auto s = line(); s.style.pattern = LinePattern::Dash;
  CHECK(hitTest(s, {8,0}, 0)); CHECK(!hitTest(s, {20,0}, 0)); CHECK(hitTest(s, {30,0}, 0));
  CHECK(countPrimitives(s) < 100);
  s.style.pattern = LinePattern::Wave;
  const auto wave = bounds(s); CHECK(wave.top < -4 && wave.bottom > 4);
  for (float width : {2.f,20.f,80.f}) {
    s = line(10, width); s.style.pattern = LinePattern::Wave;
    const auto r = bounds(s);
    CHECK(r.top < -width * .5f - 1 && r.bottom > width * .5f + 1);
    CHECK(countPrimitives(s) >= 30);
  }
}
static void pointedMarkers() {
  for (EndMarker marker : {EndMarker::Triangle, EndMarker::Arrow}) {
    auto s = line(); s.tool = Tool::Arrow; s.style.start = marker; s.style.end = marker;
    CHECK(hitTest(s, {0,0}, 0) && hitTest(s, {100,0}, 0));
    CHECK(!hitTest(s, {-1,0}, 0) && !hitTest(s, {101,0}, 0));
    CHECK(!hitTest(s, {.25f,1}, 0) && !hitTest(s, {99.75f,1}, 0));
    CHECK(hitTest(s, {50,0}, 0));
    const auto r = bounds(s); CHECK(std::abs(r.left) < .001f && std::abs(r.right - 100) < .001f);
    s.style.nib = Nib::Flat; s.style.nibAngle = 30;
    CHECK(!hitTest(s, {-1,0}, 0) && !hitTest(s, {101,0}, 0));
    s = line(10,20); s.style.start = marker; s.style.end = marker;
    CHECK(hitTest(s,{0,0},0) && hitTest(s,{10,0},0));
    CHECK(!hitTest(s,{-1,0},0) && !hitTest(s,{11,0},0));
  }
  auto s = line(0); s.style.end = EndMarker::Triangle;
  CHECK(countPrimitives(s) > 0 && hitTest(s,{0,0},0));
}
static void wholeStrokeLimits() {
  auto s = line(200000,1); s.points = {{-100000,0},{100000,0}};
  s.style.start = EndMarker::Triangle; s.style.end = EndMarker::Triangle;
  for (LinePattern pattern : {LinePattern::Dash,LinePattern::Dot,LinePattern::DashDot,
                              LinePattern::LongDash,LinePattern::DashDotDot,LinePattern::Wave}) {
    s.style.pattern = pattern; CHECK(countPrimitives(s) > 10);
    CHECK(hitTest(s, s.points.front(), 0) && hitTest(s, s.points.back(), 0));
    CHECK(!styledHitTest(s, {0,1000},0));
  }
  s.tool = Tool::Polyline; s.style.nib = Nib::Flat; s.points.clear();
  for (std::size_t i = 0; i < Document::maxPoints; ++i)
    s.points.push_back({(i & 1) ? 100000.f : -100000.f, float(i % 7), .15f + .85f * float(i & 1)});
  const auto centerline = centerlinePoints(s);
  CHECK(centerline.size() <= maxStyledCenterlinePoints);
  CHECK(centerline.front().x == s.points.front().x && centerline.back().x == s.points.back().x);
  for (LinePattern pattern : {LinePattern::DashDotDot,LinePattern::Wave}) {
    s.style.pattern = pattern; CHECK(countPrimitives(s) > 10);
    CHECK(hitTest(s,s.points.front(),0) && hitTest(s,s.points.back(),0));
  }
  s.tool = Tool::Pencil;
  CHECK(centerlinePoints(s).size() <= maxStyledCenterlinePoints); CHECK(countPrimitives(s) > 10);
  std::size_t stopped = 0;
  CHECK(!forEachStyledPrimitive(s, [&](const InkPrimitive &) { ++stopped; return false; }));
  CHECK(stopped == 1);
}
static void persistenceAndTransforms() {
  auto s = line(); s.style.pattern = LinePattern::DashDot;
  s.style.start = EndMarker::Circle; s.style.end = EndMarker::Triangle;
  s.style.nib = Nib::Flat; s.style.nibAngle = 30;
  Document doc; CHECK(doc.commit(s));
  const auto text = doc.serialize(); CHECK(text.rfind("BZINK 4\n",0) == 0);
  Document copy; CHECK(copy.load(text)); CHECK(copy.serialize() == text);
  const auto rotated = inkSelection::transformSelection({s},{0},{0,0},0,0,1,1.57079632679f);
  CHECK(std::abs(rotated[0].style.nibAngle - 120) < .001f);
  CHECK(rotated[0].color == s.color && rotated[0].style.start == s.style.start && rotated[0].style.end == s.style.end);
  CHECK(copy.load("BZINK 1\n1\n6 4294967295 2 2\n0 0\n100 0\n"));
  CHECK(hasDefaultStyle(copy.strokes.front()) && copy.strokes.front().points.front().pressure == 1);
  CHECK(copy.serialize().rfind("BZINK 1\n",0) == 0);
}
int main() {
  ordinaryStyles(); pointedMarkers(); wholeStrokeLimits(); persistenceAndTransforms();
  std::cout << "Bounded styled geometry, pointed markers and short-wave tests passed.\n";
}
