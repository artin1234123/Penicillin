#ifndef PENICILLIN_INK_RENDER_H
#define PENICILLIN_INK_RENDER_H

#include "core.h"

namespace inkRender {
struct CubicSpan {
  ink::Point start, control1, control2, end;
};
inline CubicSpan toCubic(ink::CurveSpan span) {
  return {span.start,
          {span.start.x + (span.control.x - span.start.x) * (2.f / 3.f),
           span.start.y + (span.control.y - span.start.y) * (2.f / 3.f),
           span.start.pressure + (span.control.pressure - span.start.pressure) * (2.f / 3.f)},
          {span.end.x + (span.control.x - span.end.x) * (2.f / 3.f),
           span.end.y + (span.control.y - span.end.y) * (2.f / 3.f),
           span.end.pressure + (span.control.pressure - span.end.pressure) * (2.f / 3.f)},
          span.end};
}
} // namespace inkRender

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <gdiplus.h>

namespace inkRender {
inline Gdiplus::PointF nativePoint(ink::Point p) { return {p.x, p.y}; }

inline void AddPressureSegment(Gdiplus::GraphicsPath &outline,
                               const ink::Stroke &s, ink::Point a, ink::Point b,
                               bool includeStartCap) {
  const float ra = ink::effectiveWidth(s, a) * .5f;
  const float rb = ink::effectiveWidth(s, b) * .5f;
  const double length = ink::distance(a, b);
  if (length > .00001) {
    const float nx = static_cast<float>(-(double(b.y) - a.y) / length);
    const float ny = static_cast<float>((double(b.x) - a.x) / length);
    // Clockwise polygon orientation matches AddEllipse, so winding fill forms
    // a union and never cancels a join or darkens overlapping translucent ink.
    Gdiplus::PointF quad[] = {{a.x + nx * ra, a.y + ny * ra},
                              {a.x - nx * ra, a.y - ny * ra},
                              {b.x - nx * rb, b.y - ny * rb},
                              {b.x + nx * rb, b.y + ny * rb}};
    outline.AddPolygon(quad, 4);
  }
  if (includeStartCap)
    outline.AddEllipse(a.x - ra, a.y - ra, ra * 2, ra * 2);
  outline.AddEllipse(b.x - rb, b.y - rb, rb * 2, rb * 2);
}

inline void DrawStroke(Gdiplus::Graphics &g, const ink::Stroke &s) {
  using namespace Gdiplus;
  if (s.points.empty())
    return;
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
  if (!ink::hasDefaultStyle(s)) {
    GraphicsPath outline(FillModeWinding);
    ink::forEachStyledPrimitive(s, [&](const ink::InkPrimitive &primitive) {
      if (primitive.kind == ink::InkPrimitive::Kind::Circle) {
        const float radius = primitive.radius;
        outline.AddEllipse(primitive.center.x - radius, primitive.center.y - radius,
                           radius * 2, radius * 2);
      } else if (primitive.count >= 3) {
        PointF polygon[8];
        for (std::size_t i = 0; i < primitive.count; ++i)
          polygon[i] = nativePoint(primitive.points[i]);
        outline.AddPolygon(polygon, static_cast<INT>(primitive.count));
      }
      return true;
    });
    SolidBrush brush(Color(s.color));
    g.FillPath(&brush, &outline);
    return;
  }
  Pen pen(Color(s.color), ink::effectiveWidth(s, s.points.front()));
  pen.SetStartCap(LineCapRound);
  pen.SetEndCap(LineCapRound);
  pen.SetLineJoin(LineJoinRound);
  const ink::Point a = s.points.front(), b = s.points.back();
  if (ink::isPathTool(s.tool)) {
    const auto bounds = ink::bounds(s);
    if (s.points.size() == 1 ||
        (bounds.left == bounds.right && bounds.top == bounds.bottom)) {
      SolidBrush brush(Color(s.color));
      float width = 0;
      for (const auto p : s.points)
        width = std::max(width, ink::effectiveWidth(s, p));
      g.FillEllipse(&brush, a.x - width * .5f, a.y - width * .5f, width, width);
      return;
    }
    const bool variable = std::any_of(s.points.begin(), s.points.end(),
                                    [&](ink::Point p) { return p.pressure != a.pressure; });
    if (variable) {
      GraphicsPath outline(FillModeWinding);
      bool firstSegment = true;
      ink::forEachPathSegment(s, [&](ink::Point left, ink::Point right) {
        AddPressureSegment(outline, s, left, right, firstSegment);
        firstSegment = false;
        return true;
      });
      SolidBrush brush(Color(s.color));
      g.FillPath(&brush, &outline);
      return;
    }
    GraphicsPath path;
    if (s.tool == ink::Tool::Polyline) {
      for (std::size_t i = 1; i < s.points.size(); ++i)
        path.AddLine(nativePoint(s.points[i - 1]), nativePoint(s.points[i]));
    } else {
      ink::forEachSmoothSpan(s.points, [&](ink::CurveSpan quadratic) {
        const auto cubic = toCubic(quadratic);
        path.AddBezier(nativePoint(cubic.start), nativePoint(cubic.control1),
                       nativePoint(cubic.control2), nativePoint(cubic.end));
        return true;
      });
    }
    if (s.tool == ink::Tool::Highlighter || (s.color >> 24) < 255) {
      // A single filled outline blends each covered pixel once, even when the
      // user's stroke doubles back or crosses itself. Separate strokes can
      // still accumulate translucency naturally.
      if (path.Widen(&pen, nullptr, 0.2f) == Ok) {
        path.SetFillMode(FillModeWinding);
        SolidBrush brush(Color(s.color));
        g.FillPath(&brush, &path);
      }
    } else {
      g.DrawPath(&pen, &path);
    }
    return;
  }
  if (s.points.size() < 2)
    return;
  if (s.tool == ink::Tool::Line || s.tool == ink::Tool::Arrow) {
    if (a.x == b.x && a.y == b.y) {
      SolidBrush brush(Color(s.color));
      g.FillEllipse(&brush, a.x - s.width * 0.5f, a.y - s.width * 0.5f,
                    s.width, s.width);
      return;
    }
    GraphicsPath path;
    path.AddLine(nativePoint(a), nativePoint(b));
    if (s.tool == ink::Tool::Arrow) {
      const auto head = ink::arrowHead(s);
      path.StartFigure();
      path.AddLine(nativePoint(head.left), nativePoint(head.tip));
      path.AddLine(nativePoint(head.tip), nativePoint(head.right));
    }
    g.DrawPath(&pen, &path);
    return;
  }
  const auto r = ink::bounds(s);
  const float width = r.right - r.left, height = r.bottom - r.top;
  if (width < 0.01f || height < 0.01f)
    return;
  if (s.tool == ink::Tool::Circle)
    g.DrawEllipse(&pen, r.left, r.top, width, height);
  else if (s.tool == ink::Tool::Square || s.tool == ink::Tool::Rectangle)
    g.DrawRectangle(&pen, r.left, r.top, width, height);
}
} // namespace inkRender
#endif
#endif
