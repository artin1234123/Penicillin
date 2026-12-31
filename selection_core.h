#ifndef PENICILLIN_SELECTION_CORE_H
#define PENICILLIN_SELECTION_CORE_H

#include "core.h"
#include <array>

namespace inkSelection {
using ink::Bounds;
using ink::Point;
using ink::Stroke;
using ink::Tool;

inline std::vector<unsigned char> selectionMask(std::size_t size,
                                               const std::vector<std::size_t> &indices) {
  std::vector<unsigned char> mask(size, 0);
  for (const auto i : indices)
    if (i < size)
      mask[i] = 1;
  return mask;
}
inline Bounds selectedBounds(const std::vector<Stroke> &strokes,
                             const std::vector<std::size_t> &indices) {
  Bounds result{};
  bool first = true;
  for (const auto i : indices) {
    if (i >= strokes.size() || strokes[i].points.empty())
      continue;
    auto r = ink::bounds(strokes[i]);
    float radius = ink::hasDefaultStyle(strokes[i]) ? strokes[i].width * .5f : 0;
    if (ink::hasDefaultStyle(strokes[i]) && ink::isPathTool(strokes[i].tool)) {
      radius = 0;
      for (const auto p : strokes[i].points)
        radius = std::max(radius, ink::effectiveWidth(strokes[i], p) * .5f);
    }
    r = {r.left - radius, r.top - radius, r.right + radius, r.bottom + radius};
    if (first) {
      result = r;
      first = false;
    } else {
      result = {std::min(result.left, r.left), std::min(result.top, r.top),
                std::max(result.right, r.right), std::max(result.bottom, r.bottom)};
    }
  }
  return result;
}
inline std::vector<Stroke> extractSelection(const std::vector<Stroke> &strokes,
                                          const std::vector<std::size_t> &indices) {
  const auto mask = selectionMask(strokes.size(), indices);
  std::vector<Stroke> result;
  for (std::size_t i = 0; i < strokes.size(); ++i)
    if (mask[i])
      result.push_back(strokes[i]);
  return result;
}
inline std::vector<Stroke> deleteSelection(const std::vector<Stroke> &strokes,
                                         const std::vector<std::size_t> &indices) {
  const auto mask = selectionMask(strokes.size(), indices);
  std::vector<Stroke> result;
  for (std::size_t i = 0; i < strokes.size(); ++i)
    if (!mask[i])
      result.push_back(strokes[i]);
  return result;
}
inline std::vector<Stroke> recolorSelection(const std::vector<Stroke> &strokes,
                                          const std::vector<std::size_t> &indices,
                                          unsigned rgb) {
  auto result = strokes;
  for (const auto i : indices)
    if (i < result.size())
      result[i].color = (result[i].color & 0xff000000U) | (rgb & 0x00ffffffU);
  return result;
}

inline std::vector<Stroke> transformSelection(
    const std::vector<Stroke> &strokes, const std::vector<std::size_t> &indices,
    Point center, float dx, float dy, float scale, float angleRadians) {
  auto result = strokes;
  if (!std::isfinite(center.x) || !std::isfinite(center.y) ||
      !std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(scale) ||
      !std::isfinite(angleRadians) || scale <= 0)
    return result;
  const double cosine = std::cos(angleRadians), sine = std::sin(angleRadians);
  auto transform = [&](Point p) {
    const double x = (double(p.x) - center.x) * scale;
    const double y = (double(p.y) - center.y) * scale;
    return Point{static_cast<float>(center.x + dx + x * cosine - y * sine),
                 static_cast<float>(center.y + dy + x * sine + y * cosine), p.pressure};
  };
  const auto mask = selectionMask(strokes.size(), indices);
  for (std::size_t i = 0; i < result.size(); ++i) {
    if (!mask[i] || result[i].points.empty())
      continue;
    auto &s = result[i];
    const auto r = ink::baseBounds(s);
    if (s.tool == Tool::Circle) {
      const auto c = transform({(r.left + r.right) * .5f, (r.top + r.bottom) * .5f});
      const float radius = (r.right - r.left) * .5f * scale;
      s.points = {{c.x - radius, c.y - radius, s.points.front().pressure},
                  {c.x + radius, c.y + radius, s.points.back().pressure}};
    } else {
      if ((s.tool == Tool::Rectangle || s.tool == Tool::Square) &&
          std::abs(std::sin(angleRadians)) > .000001f) {
        s.tool = Tool::Polyline;
        s.points = {{r.left, r.top}, {r.right, r.top}, {r.right, r.bottom},
                    {r.left, r.bottom}, {r.left, r.top}};
      }
      for (auto &p : s.points)
        p = transform(p);
    }
    s.width = std::clamp(s.width * scale, 1.f, 80.f);
    if (s.style.nib == ink::Nib::Flat && std::abs(angleRadians) > .000001f) {
      float angle = std::fmod(s.style.nibAngle + angleRadians * 57.29577951308232f, 180.f);
      if (angle < 0)
        angle += 180.f;
      s.style.nibAngle = angle;
    }
  }
  return result;
}

namespace detail {
inline bool overlaps(Bounds a, Bounds b) {
  return a.left <= b.right && a.right >= b.left &&
         a.top <= b.bottom && a.bottom >= b.top;
}
inline double cross(Point a, Point b, Point c) {
  return (double(b.x) - a.x) * (double(c.y) - a.y) -
         (double(b.y) - a.y) * (double(c.x) - a.x);
}
inline bool segmentsIntersect(Point a, Point b, Point c, Point d) {
  const double abC = cross(a, b, c), abD = cross(a, b, d);
  const double cdA = cross(c, d, a), cdB = cross(c, d, b);
  if (((abC > 0 && abD < 0) || (abC < 0 && abD > 0)) &&
      ((cdA > 0 && cdB < 0) || (cdA < 0 && cdB > 0)))
    return true;
  return (std::abs(abC) < 1e-5 && ink::segmentDistance(c, a, b) < 1e-4) ||
         (std::abs(abD) < 1e-5 && ink::segmentDistance(d, a, b) < 1e-4) ||
         (std::abs(cdA) < 1e-5 && ink::segmentDistance(a, c, d) < 1e-4) ||
         (std::abs(cdB) < 1e-5 && ink::segmentDistance(b, c, d) < 1e-4);
}
inline bool pointInside(Point p, const std::vector<Point> &polygon) {
  bool inside = false;
  for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
    const Point a = polygon[i], b = polygon[j];
    if (ink::segmentDistance(p, a, b) < 1e-4)
      return true;
    if ((a.y > p.y) != (b.y > p.y) &&
        p.x < (double(b.x) - a.x) * (p.y - a.y) / (double(b.y) - a.y) + a.x)
      inside = !inside;
  }
  return inside;
}
class LassoIndex {
  static constexpr int grid = 32;
  std::array<std::vector<std::size_t>, grid * grid> cells_;
  std::vector<Bounds> edgeBounds_;
  std::vector<unsigned> visited_;
  unsigned generation_ = 0;
  int cellX(float x) const {
    return std::clamp(static_cast<int>((x - area.left) /
                      std::max(1.f, area.right - area.left) * grid), 0, grid - 1);
  }
  int cellY(float y) const {
    return std::clamp(static_cast<int>((y - area.top) /
                      std::max(1.f, area.bottom - area.top) * grid), 0, grid - 1);
  }
public:
  std::vector<Point> polygon;
  Bounds area{};
  explicit LassoIndex(const std::vector<Point> &input) {
    constexpr std::size_t limit = 512;
    const std::size_t count = std::min(input.size(), limit);
    polygon.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
      const auto p = input[i * input.size() / count];
      if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
        polygon.clear();
        return;
      }
      polygon.push_back(p);
    }
    if (polygon.size() < 3)
      return;
    area = {polygon[0].x, polygon[0].y, polygon[0].x, polygon[0].y};
    for (auto p : polygon) {
      area.left = std::min(area.left, p.x); area.right = std::max(area.right, p.x);
      area.top = std::min(area.top, p.y); area.bottom = std::max(area.bottom, p.y);
    }
    visited_.resize(polygon.size());
    edgeBounds_.reserve(polygon.size());
    for (std::size_t i = 0; i < polygon.size(); ++i) {
      const Point a = polygon[i], b = polygon[(i + 1) % polygon.size()];
      edgeBounds_.push_back({std::min(a.x, b.x), std::min(a.y, b.y),
                              std::max(a.x, b.x), std::max(a.y, b.y)});
      // Index only cells near the actual edge, not every cell in a diagonal
      // edge's bounding rectangle. Half-cell sampling plus a neighboring cell
      // halo includes corner crossings while keeping dense lassos inexpensive.
      const float gridX = std::abs(b.x - a.x) / std::max(1.f, area.right - area.left) * grid;
      const float gridY = std::abs(b.y - a.y) / std::max(1.f, area.bottom - area.top) * grid;
      const int steps = std::max(1, static_cast<int>(std::ceil(std::max(gridX, gridY) * 2)));
      for (int sample = 0; sample <= steps; ++sample) {
        const float t = float(sample) / steps;
        const int cx = cellX(a.x + (b.x - a.x) * t);
        const int cy = cellY(a.y + (b.y - a.y) * t);
        for (int y = std::max(0, cy - 1); y <= std::min(grid - 1, cy + 1); ++y)
          for (int x = std::max(0, cx - 1); x <= std::min(grid - 1, cx + 1); ++x) {
            auto &cell = cells_[y * grid + x];
            if (cell.empty() || cell.back() != i)
              cell.push_back(i);
          }
      }
    }
  }
  bool touches(Point a, Point b, float radiusA, float radiusB = -1) {
    if (radiusB < 0)
      radiusB = radiusA;
    const float radius = std::max(radiusA, radiusB);
    const Bounds segment{std::min(a.x, b.x) - radius, std::min(a.y, b.y) - radius,
                         std::max(a.x, b.x) + radius, std::max(a.y, b.y) + radius};
    if (!overlaps(segment, area))
      return false;
    const double length = ink::distance(a, b);
    const float nx = length > .00001 ? static_cast<float>(-(double(b.y) - a.y) / length) : 0;
    const float ny = length > .00001 ? static_cast<float>((double(b.x) - a.x) / length) : 0;
    const Point quad[] = {{a.x + nx * radiusA, a.y + ny * radiusA},
                          {a.x - nx * radiusA, a.y - ny * radiusA},
                          {b.x - nx * radiusB, b.y - ny * radiusB},
                          {b.x + nx * radiusB, b.y + ny * radiusB}};
    if (++generation_ == 0) {
      std::fill(visited_.begin(), visited_.end(), 0);
      generation_ = 1;
    }
    for (int y = cellY(segment.top); y <= cellY(segment.bottom); ++y)
      for (int x = cellX(segment.left); x <= cellX(segment.right); ++x)
        for (const auto i : cells_[y * grid + x]) {
          if (visited_[i] == generation_)
            continue;
          visited_[i] = generation_;
          if (!overlaps(segment, edgeBounds_[i]))
            continue;
          const Point c = polygon[i], d = polygon[(i + 1) % polygon.size()];
          if (segmentsIntersect(a, b, c, d) ||
              ink::segmentDistance(a, c, d) <= radiusA ||
              ink::segmentDistance(b, c, d) <= radiusB ||
              ink::taperedSegmentHit(a, b, c, radiusA, radiusB, 0) ||
              ink::taperedSegmentHit(a, b, d, radiusA, radiusB, 0))
            return true;
          for (int side = 0; side < 4; ++side)
            if (segmentsIntersect(quad[side], quad[(side + 1) % 4], c, d))
              return true;
        }
    return false;
  }
};
template <typename Visitor>
inline bool strokeSegments(const Stroke &s, Visitor visit) {
  if (ink::isPathTool(s.tool))
    return ink::forEachPathSegment(s, visit);
  if (s.tool == Tool::Line)
    return visit(s.points.front(), s.points.back());
  if (s.tool == Tool::Arrow) {
    const auto h = ink::arrowHead(s);
    return visit(s.points.front(), s.points.back()) &&
           visit(h.left, h.tip) && visit(h.tip, h.right);
  }
  const auto r = ink::bounds(s);
  if (s.tool == Tool::Circle) {
    const float radius = (r.right - r.left) * .5f;
    const Point center{(r.left + r.right) * .5f, (r.top + r.bottom) * .5f};
    const int count = std::clamp(static_cast<int>(std::ceil(radius * .5f)), 32, 1024);
    Point previous{center.x + radius, center.y};
    for (int i = 1; i <= count; ++i) {
      const double angle = i * 6.283185307179586 / count;
      Point next{center.x + radius * static_cast<float>(std::cos(angle)),
                 center.y + radius * static_cast<float>(std::sin(angle))};
      if (!visit(previous, next))
        return false;
      previous = next;
    }
    return true;
  }
  const Point corners[] = {{r.left, r.top}, {r.right, r.top}, {r.right, r.bottom},
                            {r.left, r.bottom}, {r.left, r.top}};
  for (int i = 1; i < 5; ++i)
    if (!visit(corners[i - 1], corners[i]))
      return false;
  return true;
}
} // namespace detail

inline std::vector<std::size_t> selectLasso(const std::vector<Stroke> &strokes,
                                          const std::vector<Point> &polygon) {
  detail::LassoIndex lasso(polygon);
  std::vector<std::size_t> selected;
  if (lasso.polygon.size() < 3)
    return selected;
  for (std::size_t i = 0; i < strokes.size(); ++i) {
    const auto &s = strokes[i];
    if (s.points.empty())
      continue;
    const auto r = ink::bounds(s);
    const float radius = s.width * .5f;
    if (!detail::overlaps({r.left - radius, r.top - radius, r.right + radius,
                           r.bottom + radius}, lasso.area))
      continue;
    if (!ink::hasDefaultStyle(s)) {
      const bool hit = !ink::forEachStyledPrimitive(s, [&](const ink::InkPrimitive &p) {
        if (!detail::overlaps(ink::primitiveBounds(p), lasso.area))
          return true;
        if (p.kind == ink::InkPrimitive::Kind::Circle)
          return !(detail::pointInside(p.center, lasso.polygon) ||
                   lasso.touches(p.center, p.center, p.radius));
        if (ink::primitiveHit(p, lasso.polygon.front()))
          return false;
        for (std::size_t vertex = 0; vertex < p.count; ++vertex)
          if (detail::pointInside(p.points[vertex], lasso.polygon) ||
              lasso.touches(p.points[vertex], p.points[(vertex + 1) % p.count], 0))
            return false;
        return true;
      });
      if (hit)
        selected.push_back(i);
      continue;
    }
    // The first centerline point catches enclosed strokes. Boundary crossings
    // then use indexed segment intersections, including strokes whose original
    // sampled vertices are all outside the lasso.
    Point first = s.points.front();
    if (s.tool == Tool::Circle)
      first = {r.right, (r.top + r.bottom) * .5f};
    bool hit = detail::pointInside(first, lasso.polygon);
    if (!hit && s.points.size() == 1)
      hit = lasso.touches(first, first, ink::effectiveWidth(s, first) * .5f);
    if (!hit)
      hit = !detail::strokeSegments(s, [&](Point a, Point b) {
        const float radiusA = ink::effectiveWidth(s, a) * .5f;
        const float radiusB = ink::effectiveWidth(s, b) * .5f;
        return !lasso.touches(a, b, radiusA + .25f, radiusB + .25f);
      });
    if (hit)
      selected.push_back(i);
  }
  return selected;
}
} // namespace inkSelection
#endif
