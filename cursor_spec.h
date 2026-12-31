#ifndef PENICILLIN_CURSOR_SPEC_H
#define PENICILLIN_CURSOR_SPEC_H

#include "core.h"

namespace inkCursor {
enum class Kind { Arrow, Pencil, Eraser, Line, Circle, Square, Rectangle };

constexpr Kind forTool(ink::Tool tool) {
  switch (tool) {
  case ink::Tool::Pencil:
  case ink::Tool::Highlighter:
  case ink::Tool::Laser:
    return Kind::Pencil;
  case ink::Tool::Eraser:
    return Kind::Eraser;
  case ink::Tool::Line:
  case ink::Tool::Arrow:
    return Kind::Line;
  case ink::Tool::Circle:
    return Kind::Circle;
  case ink::Tool::Square:
    return Kind::Square;
  case ink::Tool::Rectangle:
    return Kind::Rectangle;
  default:
    return Kind::Arrow;
  }
}

struct Metrics {
  int size, hotX, hotY;
  float scale;
};

constexpr Metrics metrics(unsigned dpi) {
  const unsigned clamped = dpi < 96 ? 96 : (dpi > 384 ? 384 : dpi);
  const float scale = static_cast<float>(clamped) / 96.0f;
  // Integer rounding keeps pixel dimensions and hotspot deterministic.
  const int size = static_cast<int>((40u * clamped + 48u) / 96u);
  const int hotspot = static_cast<int>((6u * clamped + 48u) / 96u);
  return {size, hotspot, hotspot, scale};
}
} // namespace inkCursor

#endif
