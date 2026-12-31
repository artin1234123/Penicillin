#ifndef PENICILLIN_CORE_H
#define PENICILLIN_CORE_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iterator>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ink {
struct Point {
  float x, y;
  float pressure = 1.f;
};
enum class Tool {
  Mouse = 0,
  Pencil = 1,
  Eraser = 2,
  Line = 6,
  Circle = 7,
  Square = 8,
  Rectangle = 9,
  Highlighter = 11,
  Arrow = 12,
  Laser = 13,
  Lasso = 14,
  Polyline = 15
};
enum class LinePattern { Solid, Dash, Dot, DashDot, LongDash, DashDotDot, Wave };
enum class EndMarker { Default, None, Triangle, ReverseTriangle, Arrow,
                       ReverseArrow, Open, ReverseOpen, Slash, Bar, BackSlash,
                       Square, Circle };
enum class Nib { Round, Flat };
struct StrokeStyle {
  LinePattern pattern = LinePattern::Solid;
  EndMarker start = EndMarker::Default, end = EndMarker::Default;
  Nib nib = Nib::Round;
  float nibAngle = 45.f;
};
struct Stroke {
  Tool tool;
  unsigned int color;
  float width;
  std::vector<Point> points;
  StrokeStyle style{};
};
struct Bounds {
  float left, top, right, bottom;
};
inline bool hasDefaultStyle(const StrokeStyle &style) {
  return style.pattern == LinePattern::Solid && style.start == EndMarker::Default &&
         style.end == EndMarker::Default && style.nib == Nib::Round &&
         style.nibAngle == 45.f;
}
inline bool hasDefaultStyle(const Stroke &s) { return hasDefaultStyle(s.style); }
inline bool validStyle(const StrokeStyle &style) {
  return int(style.pattern) >= 0 && int(style.pattern) <= int(LinePattern::Wave) &&
         int(style.start) >= 0 && int(style.start) <= int(EndMarker::Circle) &&
         int(style.end) >= 0 && int(style.end) <= int(EndMarker::Circle) &&
         int(style.nib) >= 0 && int(style.nib) <= int(Nib::Flat) &&
         std::isfinite(style.nibAngle) && style.nibAngle >= 0 && style.nibAngle <= 180;
}
inline EndMarker effectiveStartMarker(const Stroke &s) {
  return s.style.start == EndMarker::Default ? EndMarker::None : s.style.start;
}
inline EndMarker effectiveEndMarker(const Stroke &s) {
  return s.style.end == EndMarker::Default
      ? (s.tool == Tool::Arrow ? EndMarker::Open : EndMarker::None) : s.style.end;
}

inline bool isFreehand(Tool tool) {
  return tool == Tool::Pencil || tool == Tool::Highlighter || tool == Tool::Laser;
}
inline bool isPathTool(Tool tool) {
  return isFreehand(tool) || tool == Tool::Polyline;
}
inline float effectiveWidth(const Stroke &s, Point p) {
  return s.width * (isPathTool(s.tool) ? std::clamp(p.pressure, .15f, 1.f) : 1.f);
}
inline Point midpoint(Point a, Point b) {
  return {(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f,
          (a.pressure + b.pressure) * .5f};
}
struct CurveSpan {
  Point start, control, end;
};
// Midpoint quadratics stay inside the input points' convex hull. The same
// centerline is used for drawing and erasing, so rounded corners remain erasable.
template <typename Visitor>
inline bool forEachSmoothSpan(const std::vector<Point> &points, Visitor visit) {
  if (points.size() < 2)
    return true;
  Point start = points.front();
  for (std::size_t i = 0; i < points.size(); ++i) {
    const Point end = i + 1 == points.size()
                          ? points.back()
                          : midpoint(points[i], points[i + 1]);
    if (!visit(CurveSpan{start, points[i], end}))
      return false;
    start = end;
  }
  return true;
}
struct ArrowHead {
  Point left, tip, right;
};
inline ArrowHead arrowHead(const Stroke &s) {
  if (s.points.empty())
    return {};
  const Point a = s.points.front(), b = s.points.back();
  const double dx = double(b.x) - a.x, dy = double(b.y) - a.y;
  const double length = std::hypot(dx, dy);
  if (length < 0.001)
    return {b, b, b};
  const float head = static_cast<float>(std::min(
      length * 0.45, double(std::clamp(s.width * 3.f, 10.f, 48.f))));
  const float ux = static_cast<float>(dx / length);
  const float uy = static_cast<float>(dy / length);
  const float half = head * 0.5f;
  return {{b.x - ux * head - uy * half, b.y - uy * head + ux * half},
          b,
          {b.x - ux * head + uy * half, b.y - uy * head - ux * half}};
}

inline Bounds baseBounds(const Stroke &s) {
  if (s.points.empty())
    return {0, 0, 0, 0};
  const Point a = s.points.front();
  if (isPathTool(s.tool)) {
    Bounds r{a.x, a.y, a.x, a.y};
    for (const Point p : s.points) {
      r.left = std::min(r.left, p.x);
      r.top = std::min(r.top, p.y);
      r.right = std::max(r.right, p.x);
      r.bottom = std::max(r.bottom, p.y);
    }
    return r;
  }
  Point b = s.points.back();
  if (s.tool == Tool::Square || s.tool == Tool::Circle) {
    const float side = std::max(std::abs(b.x - a.x), std::abs(b.y - a.y));
    b = {a.x + (b.x < a.x ? -side : side), a.y + (b.y < a.y ? -side : side)};
  }
  Bounds r{std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x),
           std::max(a.y, b.y)};
  if (s.tool == Tool::Arrow) {
    const auto head = arrowHead(s);
    for (Point p : {head.left, head.right}) {
      r.left = std::min(r.left, p.x);
      r.top = std::min(r.top, p.y);
      r.right = std::max(r.right, p.x);
      r.bottom = std::max(r.bottom, p.y);
    }
  }
  return r;
}

inline double distance(Point a, Point b) {
  return std::hypot(double(a.x) - b.x, double(a.y) - b.y);
}
inline double segmentDistance(Point p, Point a, Point b) {
  const double dx = double(b.x) - a.x, dy = double(b.y) - a.y;
  const double length2 = dx * dx + dy * dy;
  if (length2 == 0)
    return distance(p, a);
  const double t = std::max(
      0.0, std::min(1.0, ((double(p.x) - a.x) * dx + (double(p.y) - a.y) * dy) /
                             length2));
  return std::hypot(double(p.x) - a.x - t * dx, double(p.y) - a.y - t * dy);
}
template <typename Visitor>
inline bool flattenCurve(CurveSpan curve, Visitor &visit, unsigned depth = 0) {
  if (depth >= 10 ||
      (segmentDistance(curve.control, curve.start, curve.end) <= .2 &&
       std::abs(curve.control.pressure -
                (curve.start.pressure + curve.end.pressure) * .5f) <= .005f))
    return visit(curve.start, curve.end);
  const Point left = midpoint(curve.start, curve.control);
  const Point right = midpoint(curve.control, curve.end);
  const Point middle = midpoint(left, right);
  return flattenCurve(CurveSpan{curve.start, left, middle}, visit, depth + 1) &&
         flattenCurve(CurveSpan{middle, right, curve.end}, visit, depth + 1);
}
template <typename Visitor>
inline bool forEachPathSegment(const Stroke &s, Visitor visit) {
  if (s.tool == Tool::Polyline) {
    for (std::size_t i = 1; i < s.points.size(); ++i)
      if (!visit(s.points[i - 1], s.points[i]))
        return false;
    return true;
  }
  return forEachSmoothSpan(s.points, [&](CurveSpan span) {
    return flattenCurve(span, visit);
  });
}

// Styled ink is represented as a union of small convex polygons and circles.
// Rendering, erasing and lasso all consume this same visible geometry; dashed
// gaps remain empty and translucent overlaps blend only once per stroke.
struct InkPrimitive {
  enum class Kind { Polygon, Circle } kind = Kind::Polygon;
  std::array<Point, 8> points{};
  std::size_t count = 0;
  Point center{};
  float radius = 0;
};
inline double crossProduct(Point a, Point b, Point c) {
  return (double(b.x) - a.x) * (double(c.y) - a.y) -
         (double(b.y) - a.y) * (double(c.x) - a.x);
}
inline InkPrimitive convexPrimitive(std::array<Point, 8> points, std::size_t count) {
  std::sort(points.begin(), points.begin() + count, [](Point a, Point b) {
    return a.x < b.x || (a.x == b.x && a.y < b.y);
  });
  std::array<Point, 16> hull{};
  std::size_t size = 0;
  for (std::size_t i = 0; i < count; ++i) {
    while (size >= 2 && crossProduct(hull[size - 2], hull[size - 1], points[i]) <= 0)
      --size;
    hull[size++] = points[i];
  }
  const std::size_t lower = size + 1;
  for (std::size_t i = count; i-- > 0;) {
    while (size >= lower && crossProduct(hull[size - 2], hull[size - 1], points[i]) <= 0)
      --size;
    hull[size++] = points[i];
  }
  if (size > 1)
    --size;
  InkPrimitive result;
  result.count = std::min<std::size_t>(size, result.points.size());
  std::copy_n(hull.begin(), result.count, result.points.begin());
  return result;
}
inline InkPrimitive circlePrimitive(Point center, float radius) {
  InkPrimitive p;
  p.kind = InkPrimitive::Kind::Circle;
  p.center = center;
  p.radius = radius;
  return p;
}
inline Bounds primitiveBounds(const InkPrimitive &p) {
  if (p.kind == InkPrimitive::Kind::Circle)
    return {p.center.x - p.radius, p.center.y - p.radius,
            p.center.x + p.radius, p.center.y + p.radius};
  if (!p.count)
    return {};
  Bounds r{p.points[0].x, p.points[0].y, p.points[0].x, p.points[0].y};
  for (std::size_t i = 1; i < p.count; ++i) {
    r.left = std::min(r.left, p.points[i].x); r.right = std::max(r.right, p.points[i].x);
    r.top = std::min(r.top, p.points[i].y); r.bottom = std::max(r.bottom, p.points[i].y);
  }
  return r;
}
inline bool primitiveHit(const InkPrimitive &primitive, Point p, float radius = 0) {
  if (primitive.kind == InkPrimitive::Kind::Circle)
    return distance(p, primitive.center) <= primitive.radius + radius;
  if (!primitive.count)
    return false;
  bool positive = false, negative = false;
  for (std::size_t i = 0; i < primitive.count; ++i) {
    const Point a = primitive.points[i], b = primitive.points[(i + 1) % primitive.count];
    if (segmentDistance(p, a, b) <= radius)
      return true;
    const double cross = crossProduct(a, b, p);
    positive = positive || cross > .000001;
    negative = negative || cross < -.000001;
  }
  return !(positive && negative) && primitive.count >= 3;
}
// A saved stroke may span the full coordinate range or contain hundreds of
// thousands of samples. Styling must not multiply that input without a bound.
inline constexpr std::size_t maxStyledCenterlinePoints = 4097;
inline constexpr std::size_t maxStyledSegments = 8192;
inline constexpr std::size_t maxStyledPrimitives = 32768;
inline std::vector<Point> centerlinePoints(const Stroke &s) {
  if (s.points.empty())
    return {};
  std::vector<Point> points;
  if (isPathTool(s.tool)) {
    points.reserve(std::min(s.points.size(), maxStyledCenterlinePoints));
    points.push_back(s.points.front());
    const bool complete = forEachPathSegment(s, [&](Point, Point b) {
      if (b.x != points.back().x || b.y != points.back().y || b.pressure != points.back().pressure) {
        if (points.size() == maxStyledCenterlinePoints)
          return false;
        points.push_back(b);
      }
      return true;
    });
    if (!complete) {
      // Preserve the complete path and its endpoints at lower detail, instead
      // of dropping the tail after the flattening budget has been consumed.
      points.clear();
      const std::size_t count = std::min(s.points.size(), maxStyledCenterlinePoints);
      for (std::size_t i = 0; i < count; ++i)
        points.push_back(s.points[i * (s.points.size() - 1) / (count - 1)]);
    }
  } else if (s.tool == Tool::Line || s.tool == Tool::Arrow) {
    points = {s.points.front(), s.points.back()};
  } else {
    const auto r = baseBounds(s);
    if (s.tool == Tool::Circle) {
      const float radius = (r.right - r.left) * .5f;
      const Point center{(r.left + r.right) * .5f, (r.top + r.bottom) * .5f};
      const int count = std::clamp(static_cast<int>(std::ceil(radius * .75f)), 32, 2048);
      for (int i = 0; i <= count; ++i) {
        const double angle = i * 6.283185307179586 / count;
        points.push_back({center.x + radius * float(std::cos(angle)),
                          center.y + radius * float(std::sin(angle))});
      }
    } else {
      points = {{r.left, r.top}, {r.right, r.top}, {r.right, r.bottom},
                 {r.left, r.bottom}, {r.left, r.top}};
    }
  }
  return points;
}
inline Point interpolate(Point a, Point b, double t) {
  return {float(a.x + (b.x - a.x) * t), float(a.y + (b.y - a.y) * t),
          float(a.pressure + (b.pressure - a.pressure) * t)};
}
template <typename Visitor>
inline bool emitRoundSweep(Point a, Point b, float ra, float rb, Visitor &visit,
                           bool includeStartCap = true) {
  const double length = distance(a, b);
  if (length > .00001) {
    const float nx = float(-(double(b.y) - a.y) / length);
    const float ny = float((double(b.x) - a.x) / length);
    std::array<Point, 8> quad{{{a.x + nx * ra, a.y + ny * ra},
                              {a.x - nx * ra, a.y - ny * ra},
                              {b.x - nx * rb, b.y - ny * rb},
                              {b.x + nx * rb, b.y + ny * rb}}};
    if (!visit(convexPrimitive(quad, 4)))
      return false;
  }
  return (!includeStartCap || visit(circlePrimitive(a, ra))) &&
         visit(circlePrimitive(b, rb));
}
template <typename Visitor>
inline bool emitNibSweep(const Stroke &s, Point a, Point b, Visitor &visit,
                         bool includeStartCap = true) {
  const float wa = effectiveWidth(s, a), wb = effectiveWidth(s, b);
  if (s.style.nib == Nib::Round)
    return emitRoundSweep(a, b, wa * .5f, wb * .5f, visit, includeStartCap);
  const double angle = s.style.nibAngle * 3.141592653589793 / 180;
  const float ax = float(std::cos(angle)), ay = float(std::sin(angle));
  std::array<Point, 8> corners{};
  std::size_t n = 0;
  for (const auto &sample : {std::pair<Point, float>{a, wa}, {b, wb}})
    for (int side : {-1, 1})
      for (int edge : {-1, 1}) {
        const float broad = sample.second * .5f * side;
        const float thin = sample.second * .08f * edge;
        corners[n++] = {sample.first.x + ax * broad - ay * thin,
                         sample.first.y + ay * broad + ax * thin};
      }
  return visit(convexPrimitive(corners, n));
}
inline float markerLength(const Stroke &s, EndMarker marker, double pathLength) {
  const bool narrow = marker == EndMarker::Triangle || marker == EndMarker::ReverseTriangle;
  return float(std::min(pathLength * .45,
      double(std::clamp(s.width * (narrow ? 5.f : 3.f), narrow ? 14.f : 10.f,
                       narrow ? 72.f : 48.f))));
}
template <typename Visitor>
inline bool emitMarker(const Stroke &s, EndMarker marker, Point tip, Point direction,
                       double pathLength, Visitor &visit) {
  if (marker == EndMarker::None || marker == EndMarker::Default)
    return true;
  if (marker == EndMarker::ReverseTriangle || marker == EndMarker::ReverseArrow ||
      marker == EndMarker::ReverseOpen) {
    direction.x = -direction.x; direction.y = -direction.y;
  }
  auto at = [&](float along, float across) {
    return Point{tip.x + direction.x * along - direction.y * across,
                 tip.y + direction.y * along + direction.x * across};
  };
  const bool narrow = marker == EndMarker::Triangle || marker == EndMarker::ReverseTriangle;
  const float length = markerLength(s, marker, pathLength);
  const float half = length * (narrow ? .28f : .5f);
  if (marker == EndMarker::Triangle || marker == EndMarker::ReverseTriangle ||
      marker == EndMarker::Arrow || marker == EndMarker::ReverseArrow) {
    std::array<Point, 8> triangle{{tip, at(-length, half), at(-length, -half)}};
    return visit(convexPrimitive(triangle, 3));
  }
  if (marker == EndMarker::Open || marker == EndMarker::ReverseOpen)
    return emitRoundSweep(at(-length, half), tip, s.width * .5f, s.width * .5f, visit) &&
           emitRoundSweep(tip, at(-length, -half), s.width * .5f, s.width * .5f, visit);
  const float radius = std::clamp(s.width * 1.4f, 3.5f, 24.f);
  if (marker == EndMarker::Circle)
    return visit(circlePrimitive(tip, radius));
  if (marker == EndMarker::Square) {
    std::array<Point, 8> square{{at(-radius, -radius), at(radius, -radius),
                                at(radius, radius), at(-radius, radius)}};
    return visit(convexPrimitive(square, 4));
  }
  float slant = 0;
  if (marker == EndMarker::Slash)
    slant = -radius * .7f;
  if (marker == EndMarker::BackSlash)
    slant = radius * .7f;
  return emitRoundSweep(at(-slant, -radius), at(slant, radius),
                        s.width * .5f, s.width * .5f, visit);
}
template <typename Visitor>
inline bool forEachStyledPrimitive(const Stroke &s, Visitor visit) {
  auto points = centerlinePoints(s);
  if (points.empty())
    return true;
  std::size_t emitted = 0;
  // Reserve room for both markers even in the defensive limit path. Reaching
  // the limit is not visitor cancellation: false still means an actual hit or
  // an explicit request to stop, as required by erasing and lasso selection.
  auto shaftVisit = [&](const InkPrimitive &p) {
    if (emitted >= maxStyledPrimitives - 16)
      return true;
    ++emitted;
    return visit(p);
  };
  auto markerVisit = [&](const InkPrimitive &p) {
    if (emitted >= maxStyledPrimitives)
      return true;
    ++emitted;
    return visit(p);
  };
  double length = 0;
  for (std::size_t i = 1; i < points.size(); ++i)
    length += distance(points[i - 1], points[i]);
  Point startDirection{-1, 0}, endDirection{1, 0};
  for (std::size_t i = 1; i < points.size(); ++i) {
    const double d = distance(points[0], points[i]);
    if (d > .001) {
      startDirection = {float((points[0].x - points[i].x) / d), float((points[0].y - points[i].y) / d)};
      break;
    }
  }
  for (std::size_t i = points.size(); i-- > 1;) {
    const double d = distance(points.back(), points[i - 1]);
    if (d > .001) {
      endDirection = {float((points.back().x - points[i - 1].x) / d),
                       float((points.back().y - points[i - 1].y) / d)};
      break;
    }
  }
  const Point start = points.front(), end = points.back();
  if (s.style.pattern == LinePattern::Wave && length > .001) {
    const double amplitude = std::max(2., s.width * .75);
    const double wavelength = std::max(16., s.width * 6.);
    const std::size_t available = maxStyledSegments - (points.size() - 1);
    const double cycles = std::clamp(std::round(length / wavelength), 1.,
                                     double(std::max<std::size_t>(1, available / 20)));
    const double frequency = cycles * 6.283185307179586 / length;
    // The actual cycle can be shorter than the preferred wavelength. Sampling
    // that cycle keeps short waves from landing only on sine's zero crossings.
    const double sampleStep = length / (cycles * 20);
    std::vector<Point> wave{points.front()};
    wave.reserve(std::min(maxStyledSegments + 1,
                           points.size() + static_cast<std::size_t>(cycles * 20)));
    double traveled = 0;
    for (std::size_t i = 1; i < points.size(); ++i) {
      const Point a = points[i - 1], b = points[i];
      const double segmentLength = distance(a, b);
      if (segmentLength < .00001)
        continue;
      const std::size_t remainingSegments = points.size() - i - 1;
      const std::size_t allowed = maxStyledSegments + 1 - wave.size() - remainingSegments;
      const int samples = static_cast<int>(std::clamp(std::ceil(segmentLength / sampleStep),
                                                      1., double(allowed)));
      for (int sample = 1; sample <= samples; ++sample) {
        const double t = double(sample) / samples;
        auto p = interpolate(a, b, t);
        const double offset = amplitude * std::sin((traveled + t * segmentLength) * frequency);
        p.x += float(-(b.y - a.y) / segmentLength * offset);
        p.y += float((b.x - a.x) / segmentLength * offset);
        wave.push_back(p);
      }
      traveled += segmentLength;
    }
    wave.back() = end;
    points = std::move(wave);
  }
  const float unit = std::max(2.f, s.width);
  std::vector<float> pattern;
  switch (s.style.pattern) {
  case LinePattern::Dash: pattern = {4 * unit, 2 * unit}; break;
  case LinePattern::Dot: pattern = {.05f * unit, 2.5f * unit}; break;
  case LinePattern::DashDot: pattern = {4 * unit, 2 * unit, .05f * unit, 2 * unit}; break;
  case LinePattern::LongDash: pattern = {8 * unit, 2 * unit}; break;
  case LinePattern::DashDotDot: pattern = {4 * unit, 2 * unit, .05f * unit, 2 * unit, .05f * unit, 2 * unit}; break;
  default: break;
  }
  if (!pattern.empty()) {
    double period = 0;
    for (float part : pattern)
      period += part;
    const double available = double(maxStyledSegments - (points.size() - 1) - pattern.size());
    const double stretch = std::max(1., length * pattern.size() / (period * available));
    for (float &part : pattern)
      part = static_cast<float>(part * stretch);
  }
  const EndMarker startMarker = effectiveStartMarker(s), endMarker = effectiveEndMarker(s);
  auto shaftInset = [&](EndMarker marker) {
    if (length < .00001 || (marker != EndMarker::Triangle && marker != EndMarker::Arrow))
      return 0.;
    // A round/flat nib centered at the tip sticks past a filled arrowhead.
    // Finish the shaft inside the head, retaining the original marker tip.
    return std::max(double(markerLength(s, marker, length)), double(s.width) * .51);
  };
  const double startInset = shaftInset(startMarker), endInset = shaftInset(endMarker);
  double visibleLength = 0;
  for (std::size_t i = 1; i < points.size(); ++i)
    visibleLength += distance(points[i - 1], points[i]);
  const double shaftEnd = visibleLength - endInset;
  auto sweep = [&](Point a, Point b, double from, double to, bool firstCap) {
    if (from >= shaftEnd || to <= startInset || shaftEnd <= startInset)
      return true;
    const double span = to - from;
    if (span > .00001) {
      const Point originalA = a;
      if (from < startInset)
        a = interpolate(originalA, b, (startInset - from) / span);
      if (to > shaftEnd)
        b = interpolate(originalA, b, (shaftEnd - from) / span);
    }
    return emitNibSweep(s, a, b, shaftVisit, firstCap || from < startInset);
  };
  if (points.size() == 1 || length < .00001) {
    if (startInset == 0 && endInset == 0 &&
        !emitNibSweep(s, points.front(), points.front(), shaftVisit))
      return false;
  } else {
    std::size_t patternIndex = 0;
    double remaining = pattern.empty() ? 0 : pattern.front();
    bool newRun = true;
    double traveled = 0;
    for (std::size_t i = 1; i < points.size(); ++i) {
      const Point a = points[i - 1], b = points[i];
      const double segmentLength = distance(a, b);
      if (segmentLength < .00001)
        continue;
      if (pattern.empty()) {
        if (!sweep(a, b, traveled, traveled + segmentLength, newRun))
          return false;
        newRun = false;
        traveled += segmentLength;
        continue;
      }
      double used = 0;
      while (used < segmentLength - .000001) {
        const double take = std::min(remaining, segmentLength - used);
        if ((patternIndex & 1) == 0 &&
            !sweep(interpolate(a, b, used / segmentLength),
                   interpolate(a, b, (used + take) / segmentLength),
                   traveled + used, traveled + used + take, newRun))
          return false;
        newRun = false;
        used += take;
        remaining -= take;
        if (remaining < .000001) {
          patternIndex = (patternIndex + 1) % pattern.size();
          remaining = pattern[patternIndex];
          newRun = true;
        }
      }
      traveled += segmentLength;
    }
  }
  return emitMarker(s, startMarker, start, startDirection, length, markerVisit) &&
         emitMarker(s, endMarker, end, endDirection, length, markerVisit);
}
inline Bounds styledBounds(const Stroke &s) {
  Bounds result{};
  bool first = true;
  forEachStyledPrimitive(s, [&](const InkPrimitive &p) {
    const auto b = primitiveBounds(p);
    if (first) { result = b; first = false; }
    else result = {std::min(result.left, b.left), std::min(result.top, b.top),
                   std::max(result.right, b.right), std::max(result.bottom, b.bottom)};
    return true;
  });
  return result;
}
inline Bounds bounds(const Stroke &s) {
  return hasDefaultStyle(s) ? baseBounds(s) : styledBounds(s);
}
inline bool styledHitTest(const Stroke &s, Point point, float radius) {
  return !forEachStyledPrimitive(s, [&](const InkPrimitive &p) {
    const auto r = primitiveBounds(p);
    if (point.x < r.left - radius || point.x > r.right + radius ||
        point.y < r.top - radius || point.y > r.bottom + radius)
      return true;
    return !primitiveHit(p, point, radius);
  });
}
inline bool taperedSegmentHit(Point a, Point b, Point p, float ra, float rb,
                              float radius) {
  const double dx = double(b.x) - a.x, dy = double(b.y) - a.y;
  const double length = std::hypot(dx, dy);
  if (distance(p, a) <= radius + ra || distance(p, b) <= radius + rb)
    return true;
  if (length < .00001)
    return false;
  const double along = ((p.x - a.x) * dx + (p.y - a.y) * dy) / length;
  const double normal = std::abs((p.x - a.x) * dy - (p.y - a.y) * dx) / length;
  if (along >= 0 && along <= length && normal <= ra + (rb - ra) * along / length)
    return true;
  const float nx = static_cast<float>(-dy / length), ny = static_cast<float>(dx / length);
  return segmentDistance(p, {a.x + nx * ra, a.y + ny * ra},
                         {b.x + nx * rb, b.y + ny * rb}) <= radius ||
         segmentDistance(p, {a.x - nx * ra, a.y - ny * ra},
                         {b.x - nx * rb, b.y - ny * rb}) <= radius;
}
inline bool pressureSegmentHit(Point a, Point b, Point p, float width,
                               float radius) {
  return taperedSegmentHit(a, b, p, width * a.pressure * .5f,
                           width * b.pressure * .5f, radius + .25f);
}
inline bool hitCurve(CurveSpan curve, Point p, float width, float radius,
                     unsigned depth = 0) {
  const double tolerance = radius + width * .5 *
      std::max({curve.start.pressure, curve.control.pressure, curve.end.pressure});
  if (p.x < std::min({curve.start.x, curve.control.x, curve.end.x}) - tolerance ||
      p.x > std::max({curve.start.x, curve.control.x, curve.end.x}) + tolerance ||
      p.y < std::min({curve.start.y, curve.control.y, curve.end.y}) - tolerance ||
      p.y > std::max({curve.start.y, curve.control.y, curve.end.y}) + tolerance)
    return false;
  if (depth >= 10 ||
      (segmentDistance(curve.control, curve.start, curve.end) <= .2 &&
       std::abs(curve.control.pressure -
                (curve.start.pressure + curve.end.pressure) * .5f) <= .005f))
    return pressureSegmentHit(curve.start, curve.end, p, width, radius);
  const Point left = midpoint(curve.start, curve.control);
  const Point right = midpoint(curve.control, curve.end);
  const Point center = midpoint(left, right);
  return hitCurve({curve.start, left, center}, p, width, radius, depth + 1) ||
         hitCurve({center, right, curve.end}, p, width, radius, depth + 1);
}
inline bool hitTest(const Stroke &s, Point p, float radius, const Bounds &r) {
  if (s.points.empty() || !std::isfinite(p.x) || !std::isfinite(p.y) ||
      !std::isfinite(radius) || radius < 0)
    return false;
  const double tolerance = double(radius) + s.width / 2.0;
  if (p.x < r.left - tolerance || p.x > r.right + tolerance ||
      p.y < r.top - tolerance || p.y > r.bottom + tolerance)
    return false;
  if (!hasDefaultStyle(s))
    return styledHitTest(s, p, radius);
  if (isPathTool(s.tool)) {
    if (s.points.size() == 1)
      return distance(p, s.points[0]) <= radius + effectiveWidth(s, s.points[0]) * .5;
    if (s.tool == Tool::Polyline)
      return !forEachPathSegment(s, [&](Point a, Point b) {
        return !pressureSegmentHit(a, b, p, s.width, radius);
      });
    return !forEachSmoothSpan(s.points, [&](CurveSpan span) {
      return !hitCurve(span, p, s.width, radius);
    });
  }
  if (s.tool == Tool::Line)
    return segmentDistance(p, s.points.front(), s.points.back()) <= tolerance;
  if (s.tool == Tool::Arrow) {
    const auto head = arrowHead(s);
    return segmentDistance(p, s.points.front(), s.points.back()) <= tolerance ||
           segmentDistance(p, head.left, head.tip) <= tolerance ||
           segmentDistance(p, head.tip, head.right) <= tolerance;
  }
  if (s.tool == Tool::Circle) {
    const Point center = {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    return std::abs(distance(p, center) - (r.right - r.left) / 2.0) <=
           tolerance;
  }
  if (s.tool == Tool::Rectangle || s.tool == Tool::Square) {
    const Point corners[] = {{r.left, r.top},
                             {r.right, r.top},
                             {r.right, r.bottom},
                             {r.left, r.bottom}};
    for (int i = 0; i < 4; ++i)
      if (segmentDistance(p, corners[i], corners[(i + 1) % 4]) <= tolerance)
        return true;
  }
  return false;
}
inline bool hitTest(const Stroke &s, Point p, float radius) {
  return hitTest(s, p, radius, bounds(s));
}

class Document {
public:
  static constexpr std::size_t maxStrokes = 20000;
  static constexpr std::size_t maxPoints = 300000;
  static constexpr std::size_t maxFileBytes = 32 * 1024 * 1024;
  static constexpr std::size_t historyLimit = 100;
  // Each history stack has both an action limit and an allocation budget.
  static constexpr std::size_t historyByteLimit = 32 * 1024 * 1024;
  // Read directly for rendering; edits must use Document operations (or call
  // invalidateBounds after a direct edit) to keep eraser geometry in sync.
  std::vector<Stroke> strokes;
  void invalidateBounds() { boundsValid_ = false; }

  bool replace(std::vector<Stroke> next) {
    if (!validScene(next))
      return false;
    endGroup();
    remember();
    strokes = std::move(next);
    invalidateBounds();
    return true;
  }
  bool append(std::vector<Stroke> added) {
    if (added.empty() || strokes.size() > maxStrokes ||
        added.size() > maxStrokes - strokes.size() ||
        !validScene(added) || !validScene(strokes))
      return false;
    std::size_t total = 0;
    for (const auto &s : strokes)
      total += s.points.size();
    for (const auto &s : added) {
      if (s.points.size() > maxPoints - total)
        return false;
      total += s.points.size();
    }
    endGroup();
    remember();
    strokes.insert(strokes.end(), std::make_move_iterator(added.begin()),
                   std::make_move_iterator(added.end()));
    invalidateBounds();
    return true;
  }

  bool commit(Stroke stroke) {
    if (!validStroke(stroke) || strokes.size() >= maxStrokes)
      return false;
    std::size_t total = stroke.points.size();
    for (const auto &s : strokes) {
      if (s.points.size() > maxPoints - total)
        return false;
      total += s.points.size();
    }
    remember();
    strokes.push_back(std::move(stroke));
    if (boundsValid_)
      strokeBounds_.push_back(bounds(strokes.back()));
    return true;
  }
  bool eraseAt(Point p, float radius) {
    ensureBounds();
    std::vector<unsigned char> hits;
    hits.reserve(strokes.size());
    bool any = false;
    for (std::size_t i = 0; i < strokes.size(); ++i) {
      const bool hit = hitTest(strokes[i], p, radius, strokeBounds_[i]);
      hits.push_back(static_cast<unsigned char>(hit));
      any = any || hit;
    }
    if (!any)
      return false;
    remember();
    std::size_t index = 0;
    strokes.erase(
        std::remove_if(strokes.begin(), strokes.end(),
                        [&](const Stroke &) { return hits[index++] != 0; }),
        strokes.end());
    index = 0;
    strokeBounds_.erase(
        std::remove_if(strokeBounds_.begin(), strokeBounds_.end(),
                       [&](const Bounds &) { return hits[index++] != 0; }),
        strokeBounds_.end());
    return true;
  }
  bool clear() {
    if (strokes.empty())
      return false;
    remember();
    strokes.clear();
    strokeBounds_.clear();
    boundsValid_ = true;
    return true;
  }
  void beginGroup() {
    endGroup();
    groupActive_ = true;
  }
  void endGroup() {
    groupActive_ = false;
    groupSaved_ = false;
  }
  bool undo() {
    endGroup();
    if (!canUndo())
      return false;
    push(redo_, std::move(strokes));
    strokes = std::move(undo_.back());
    invalidateBounds();
    undo_.pop_back();
    return true;
  }
  bool redo() {
    endGroup();
    if (!canRedo())
      return false;
    push(undo_, std::move(strokes));
    strokes = std::move(redo_.back());
    invalidateBounds();
    redo_.pop_back();
    return true;
  }
  void resetHistory() {
    endGroup();
    undo_.clear();
    redo_.clear();
  }
  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }
  std::string serialize() const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    const bool extended = std::any_of(strokes.begin(), strokes.end(),
                                     [](const Stroke &s) {
                                       return s.tool == Tool::Highlighter ||
                                              s.tool == Tool::Arrow;
                                     });
    const bool modern = std::any_of(strokes.begin(), strokes.end(), [](const Stroke &s) {
      return s.tool == Tool::Polyline || std::any_of(s.points.begin(), s.points.end(),
                        [](Point p) { return p.pressure != 1.f; });
    });
    const bool styled = std::any_of(strokes.begin(), strokes.end(),
                                    [](const Stroke &s) { return !hasDefaultStyle(s); });
    const int version = styled ? 4 : modern ? 3 : extended ? 2 : 1;
    out << "BZINK " << version << '\n' << strokes.size() << '\n';
    out << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (const auto &s : strokes) {
      out << static_cast<int>(s.tool) << ' ' << s.color << ' ' << s.width << ' '
          << s.points.size();
      if (version == 4)
        out << ' ' << int(s.style.pattern) << ' ' << int(s.style.start) << ' '
            << int(s.style.end) << ' ' << int(s.style.nib) << ' ' << s.style.nibAngle;
      out << '\n';
      for (Point p : s.points) {
        out << p.x << ' ' << p.y;
        if (version >= 3)
          out << ' ' << p.pressure;
        out << '\n';
      }
    }
    return out.str();
  }
  bool load(const std::string &data) {
    if (data.size() > maxFileBytes)
      return false;
    std::istringstream in(data);
    in.imbue(std::locale::classic());
    std::string magic;
    int version = 0;
    long long count = 0;
    if (!(in >> magic >> version >> count) || magic != "BZINK" ||
        (version < 1 || version > 4) || count < 0 ||
        count > static_cast<long long>(maxStrokes))
      return false;
    std::vector<Stroke> next;
    next.reserve(static_cast<std::size_t>(count));
    std::size_t total = 0;
    for (long long i = 0; i < count; ++i) {
      int tool = 0;
      long long color = 0, points = 0;
      float width = 0;
      if (!(in >> tool >> color >> width >> points) || color < 0 ||
          color > 4294967295LL || points < 1 ||
          points > static_cast<long long>(maxPoints - total))
        return false;
      Stroke s{
          static_cast<Tool>(tool), static_cast<unsigned int>(color), width, {}};
      if (version == 4) {
        int pattern = 0, start = 0, end = 0, nib = 0;
        if (!(in >> pattern >> start >> end >> nib >> s.style.nibAngle))
          return false;
        s.style.pattern = static_cast<LinePattern>(pattern);
        s.style.start = static_cast<EndMarker>(start);
        s.style.end = static_cast<EndMarker>(end);
        s.style.nib = static_cast<Nib>(nib);
        if (!validStyle(s.style))
          return false;
      }
      if (!validTool(s.tool) ||
          (version == 1 && (s.tool == Tool::Highlighter || s.tool == Tool::Arrow)) ||
          (version < 3 && s.tool == Tool::Polyline) ||
          !std::isfinite(width) || width < 1 || width > 80 ||
          (!isPathTool(s.tool) && points != 2))
        return false;
      s.points.reserve(static_cast<std::size_t>(points));
      for (long long j = 0; j < points; ++j) {
        Point p{};
        if (!(in >> p.x >> p.y) || (version >= 3 && !(in >> p.pressure)) ||
            !validPoint(p))
          return false;
        s.points.push_back(p);
      }
      total += s.points.size();
      next.push_back(std::move(s));
    }
    in >> std::ws;
    if (!in.eof())
      return false;
    endGroup();
    remember();
    strokes = std::move(next);
    invalidateBounds();
    return true;
  }

private:
  using Snapshot = std::vector<Stroke>;
  std::vector<Snapshot> undo_, redo_;
  std::vector<Bounds> strokeBounds_;
  bool boundsValid_ = false;
  bool groupActive_ = false, groupSaved_ = false;
  void ensureBounds() {
    if (boundsValid_ && strokeBounds_.size() == strokes.size())
      return;
    strokeBounds_.clear();
    strokeBounds_.reserve(strokes.size());
    for (const auto &stroke : strokes)
      strokeBounds_.push_back(bounds(stroke));
    boundsValid_ = true;
  }
  static bool validTool(Tool t) {
    return t == Tool::Pencil || t == Tool::Line || t == Tool::Circle ||
           t == Tool::Square || t == Tool::Rectangle ||
           t == Tool::Highlighter || t == Tool::Arrow || t == Tool::Polyline;
  }
  static bool validPoint(Point p) {
    return std::isfinite(p.x) && std::isfinite(p.y) &&
           std::abs(p.x) <= 100000 && std::abs(p.y) <= 100000 &&
           std::isfinite(p.pressure) && p.pressure >= .15f && p.pressure <= 1.f;
  }
  static bool validStroke(const Stroke &s) {
    if (!validTool(s.tool) || !validStyle(s.style) || !std::isfinite(s.width) || s.width < 1 ||
        s.width > 80 || s.points.empty() || s.points.size() > maxPoints ||
        (!isPathTool(s.tool) && s.points.size() != 2))
      return false;
    return std::all_of(s.points.begin(), s.points.end(), validPoint);
  }
  static bool validScene(const std::vector<Stroke> &scene) {
    if (scene.size() > maxStrokes)
      return false;
    std::size_t total = 0;
    for (const auto &s : scene) {
      if (!validStroke(s) || s.points.size() > maxPoints - total)
        return false;
      total += s.points.size();
    }
    return true;
  }
  static void push(std::vector<Snapshot> &history, Snapshot value) {
    if (history.size() >= historyLimit)
      history.erase(history.begin());
    history.push_back(std::move(value));
    std::size_t bytes = 0;
    for (const auto &snapshot : history)
      bytes += snapshotBytes(snapshot);
    std::size_t remove = 0;
    while (bytes > historyByteLimit && remove + 1 < history.size()) {
      bytes -= snapshotBytes(history[remove]);
      ++remove;
    }
    if (remove)
      history.erase(history.begin(), history.begin() + remove);
  }
  static std::size_t snapshotBytes(const Snapshot &snapshot) {
    std::size_t bytes = snapshot.capacity() * sizeof(Stroke);
    for (const auto &stroke : snapshot)
      bytes += stroke.points.capacity() * sizeof(Point);
    return bytes;
  }
  void remember() {
    if (groupActive_ && groupSaved_)
      return;
    push(undo_, strokes);
    redo_.clear();
    if (groupActive_)
      groupSaved_ = true;
  }
};
} // namespace ink
#endif
