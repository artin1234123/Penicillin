#ifndef PENICILLIN_INTERACTION_CORE_H
#define PENICILLIN_INTERACTION_CORE_H
#include "core.h"
#include <cstdint>
namespace inkInteraction {
constexpr std::uint64_t laserIdleMs = 2000;
constexpr std::uint64_t straightenHoldMs = 1000;
constexpr std::uint64_t penPauseMs = 3000;
inline bool laserExpired(std::uint64_t now, std::uint64_t lastInput, bool writing,
                         std::uint64_t idleMs = laserIdleMs) {
  return !writing && now >= lastInput && now - lastInput >= idleMs;
}

// Measure pauses from the last meaningful motion, ignoring small pen jitter.
struct PenPause {
  ink::Point anchor{};
  std::uint64_t since = 0;

  void reset(ink::Point p, std::uint64_t now) { anchor = p; since = now; }
  void move(ink::Point p, std::uint64_t now) {
    if (ink::distance(p, anchor) > 3.) reset(p, now);
  }
  bool ready(const ink::Stroke &stroke, std::uint64_t now) const {
    return stroke.tool == ink::Tool::Pencil && stroke.points.size() > 1 &&
           ink::distance(stroke.points.front(), stroke.points.back()) > 4. &&
           now >= since && now - since >= penPauseMs;
  }
};

struct MagnetPoint {
  ink::Point point;
  bool snapped = false;
};

inline MagnetPoint magnetize(ink::Point p, const std::vector<ink::Stroke> &strokes,
                             double radius, const ink::Point *start = nullptr) {
  using ink::Point;
  using ink::Tool;
  MagnetPoint result{p};
  double best = radius;
  auto offer = [&](Point candidate) {
    const double gap = ink::distance(p, candidate);
    if (gap <= best && (!result.snapped || gap < best)) {
      best = gap;
      result = {candidate, true};
    }
  };
  // Newest strokes win ties. Work with nominal geometry so dashed lines
  // and circles keep their connection points even in a gap in the pattern.
  for (auto it = strokes.rbegin(); it != strokes.rend(); ++it) {
    if (it->points.size() < 2) continue;
    if (it->tool == Tool::Line || it->tool == Tool::Arrow) {
      offer(it->points.front());
      offer(it->points.back());
    } else if (it->tool == Tool::Circle) {
      const auto bounds = ink::baseBounds(*it);
      const Point center{(bounds.left + bounds.right) * .5f,
                         (bounds.top + bounds.bottom) * .5f};
      const auto r = (bounds.right - bounds.left) * .5f;
      const auto distance = ink::distance(p, center);
      if (r > 0 && distance > 0 && std::abs(distance - r) <= best) {
        // A line from an outside point has two possible contacts. Prefer the
        // true tangent only when the pointer is close to that contact.
        if (start) {
          const double dx = double(start->x) - center.x, dy = double(start->y) - center.y;
          const double d2 = dx * dx + dy * dy, r2 = double(r) * r;
          if (d2 > r2) {
            const double along = r2 / d2, across = r * std::sqrt(d2 - r2) / d2;
            const Point first{float(center.x + dx * along - dy * across),
                              float(center.y + dy * along + dx * across)};
            const Point second{float(center.x + dx * along + dy * across),
                               float(center.y + dy * along - dx * across)};
            const Point contact = ink::distance(p, first) <= ink::distance(p, second) ? first : second;
            if (ink::distance(p, contact) <= radius) {
              offer(contact);
              continue;
            }
          }
        }
        const auto scale = float(r / distance);
        offer({center.x + (p.x - center.x) * scale,
               center.y + (p.y - center.y) * scale});
      }
    } else if (it->tool == Tool::Square || it->tool == Tool::Rectangle) {
      const auto bounds = ink::baseBounds(*it);
      const float x = std::clamp(p.x, bounds.left, bounds.right);
      const float y = std::clamp(p.y, bounds.top, bounds.bottom);
      offer({x, bounds.top});
      offer({x, bounds.bottom});
      offer({bounds.left, y});
      offer({bounds.right, y});
    }
  }
  return result;
}
inline double angleDegrees(ink::Point a, ink::Point b) {
  double degrees = std::atan2(double(a.y) - b.y, double(b.x) - a.x) * 180.0 / 3.14159265358979323846;
  if (degrees < 0) degrees += 360;
  return degrees;
}
inline ink::Point snapLine(ink::Point a, ink::Point b, bool snap) {
  if (!snap) return b;
  const double length = ink::distance(a, b);
  const double step = 3.14159265358979323846 / 12.0;
  const double angle = std::round(std::atan2(double(b.y)-a.y,double(b.x)-a.x)/step)*step;
  return {a.x + float(std::cos(angle)*length), a.y + float(std::sin(angle)*length)};
}
inline bool straighten(ink::Stroke &stroke) {
  if (stroke.tool != ink::Tool::Pencil || stroke.points.empty()) return false;
  const auto first=stroke.points.front(), last=stroke.points.back();
  stroke.tool=ink::Tool::Line;
  stroke.style={}; // Straightening creates an ordinary endpoint line, including from a flat nib.
  stroke.points={first,last};
  return true;
}
}
#endif
