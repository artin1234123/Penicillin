#ifndef PENICILLIN_TOOL_SETTINGS_H
#define PENICILLIN_TOOL_SETTINGS_H
#include "core.h"
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

namespace inkSettings {
enum class Shape { Circle, Square, Rectangle, Graph };
struct ToolSettings {
  float width = 4;
  float opacity = 1;
  unsigned color = 0xFFFF4665;
  bool pressure = false;
  ink::StrokeStyle style{};
};
struct Preferences {
  ToolSettings pen{4, 1, 0xFFFF4665, false, {}};
  ToolSettings highlighter{16, .35f, 0xFFFFD84D, false, {}};
  ToolSettings laser{4, 1, 0xFFFF3B30, false, {}};
  ToolSettings line{4, 1, 0xFFFF4665, false, {}};
  ToolSettings arrow{4, 1, 0xFFFF4665, false, {}};
  ToolSettings shapes{4, 1, 0xFFFF4665, false, {}};
  bool lineSnap = false;
  float laserIdleSeconds = 2;
  Shape shape = Shape::Circle;
};
constexpr unsigned laserIdleTimeoutMs = 2000;
inline bool isShapeTool(ink::Tool tool) {
  return tool == ink::Tool::Circle || tool == ink::Tool::Square || tool == ink::Tool::Rectangle;
}
inline bool validLaserIdle(float seconds) {
  return std::isfinite(seconds) && seconds >= .5f && seconds <= 30.f;
}
inline unsigned laserIdleMilliseconds(const Preferences &p) {
  return validLaserIdle(p.laserIdleSeconds)
      ? static_cast<unsigned>(std::lround(p.laserIdleSeconds * 1000.f)) : laserIdleTimeoutMs;
}
inline bool valid(const ToolSettings &s) {
  return std::isfinite(s.width) && s.width >= 1 && s.width <= 80 &&
         std::isfinite(s.opacity) && s.opacity >= .05f && s.opacity <= 1 &&
         (s.color >> 24) == 255 &&
         static_cast<int>(s.style.pattern) >= 0 && s.style.pattern <= ink::LinePattern::Wave &&
         static_cast<int>(s.style.start) >= 0 && s.style.start <= ink::EndMarker::Circle &&
         static_cast<int>(s.style.end) >= 0 && s.style.end <= ink::EndMarker::Circle &&
         static_cast<int>(s.style.nib) >= 0 && s.style.nib <= ink::Nib::Flat &&
         std::isfinite(s.style.nibAngle) && s.style.nibAngle >= 0 && s.style.nibAngle <= 180;
}
inline bool valid(const Preferences &p) {
  return valid(p.pen) && valid(p.highlighter) && valid(p.laser) && valid(p.line) && valid(p.arrow) &&
         valid(p.shapes) && validLaserIdle(p.laserIdleSeconds) &&
         static_cast<int>(p.shape) >= 0 && p.shape <= Shape::Graph &&
         !p.highlighter.pressure && !p.laser.pressure && !p.line.pressure && !p.arrow.pressure &&
         !p.shapes.pressure;
}
inline ToolSettings &forTool(Preferences &p, ink::Tool tool) {
  return tool == ink::Tool::Highlighter ? p.highlighter :
         tool == ink::Tool::Laser ? p.laser : tool == ink::Tool::Line ? p.line :
         tool == ink::Tool::Arrow ? p.arrow : isShapeTool(tool) ? p.shapes : p.pen;
}
inline const ToolSettings &forTool(const Preferences &p, ink::Tool tool) {
  return tool == ink::Tool::Highlighter ? p.highlighter :
         tool == ink::Tool::Laser ? p.laser : tool == ink::Tool::Line ? p.line :
         tool == ink::Tool::Arrow ? p.arrow : isShapeTool(tool) ? p.shapes : p.pen;
}
inline unsigned withOpacity(unsigned color, float opacity) {
  const unsigned alpha = static_cast<unsigned>(std::lround(std::clamp(opacity, .05f, 1.f) * 255));
  return (color & 0xFFFFFFu) | (alpha << 24);
}
inline std::string serialize(const Preferences &p) {
  if (!valid(p)) return {};
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << "BZTOOLS 3\n" << std::setprecision(9);
  for (const auto *s : {&p.pen, &p.highlighter, &p.laser, &p.line, &p.arrow, &p.shapes})
    out << s->width << ' ' << s->opacity << ' ' << s->color << ' ' << s->pressure << ' '
        << static_cast<int>(s->style.pattern) << ' ' << static_cast<int>(s->style.start) << ' '
        << static_cast<int>(s->style.end) << ' ' << static_cast<int>(s->style.nib) << ' '
        << s->style.nibAngle << '\n';
  out << p.lineSnap << ' ' << p.laserIdleSeconds << ' ' << static_cast<int>(p.shape) << '\n';
  return out.str();
}
inline bool parse(const std::string &text, Preferences &result) {
  if (text.size() > 4096) return false;
  std::istringstream in(text);
  in.imbue(std::locale::classic());
  std::string magic;
  int version = 0;
  if (!(in >> magic >> version) || magic != "BZTOOLS" || version < 1 || version > 3) return false;
  Preferences next;
  auto settings = {&next.pen, &next.highlighter, &next.laser, &next.line, &next.arrow, &next.shapes};
  int index = 0;
  for (auto *s : settings) {
    if (index++ >= (version == 1 ? 3 : version == 2 ? 5 : 6)) break;
    unsigned long long color = 0;
    int pressure = 0;
    if (!(in >> s->width >> s->opacity >> color >> pressure) || color > 0xFFFFFFFFull ||
        (pressure != 0 && pressure != 1)) return false;
    s->color = static_cast<unsigned>(color);
    s->pressure = pressure != 0;
    if (version >= 2) {
      int pattern=0, start=0, end=0, nib=0;
      if (!(in >> pattern >> start >> end >> nib >> s->style.nibAngle) ||
          pattern < 0 || pattern > static_cast<int>(ink::LinePattern::Wave) ||
          start < 0 || start > static_cast<int>(ink::EndMarker::Circle) ||
          end < 0 || end > static_cast<int>(ink::EndMarker::Circle) ||
          nib < 0 || nib > static_cast<int>(ink::Nib::Flat)) return false;
      s->style.pattern=static_cast<ink::LinePattern>(pattern);
      s->style.start=static_cast<ink::EndMarker>(start);
      s->style.end=static_cast<ink::EndMarker>(end);
      s->style.nib=static_cast<ink::Nib>(nib);
    }
  }
  if (version == 3) {
    int snap=0, shape=0;
    if (!(in >> snap >> next.laserIdleSeconds >> shape) || (snap != 0 && snap != 1) ||
        shape < 0 || shape > static_cast<int>(Shape::Graph)) return false;
    next.lineSnap = snap != 0;
    next.shape = static_cast<Shape>(shape);
  }
  in >> std::ws;
  if (!in.eof() || !valid(next)) return false;
  result = next;
  return true;
}
} // namespace inkSettings
#endif
