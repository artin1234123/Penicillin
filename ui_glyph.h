#ifndef PENICILLIN_UI_GLYPH_H
#define PENICILLIN_UI_GLYPH_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <gdiplus.h>
#include <initializer_list>

namespace inkUI {
// RECT is in logical toolbar coordinates. Normalize the HDC before applying
// the explicit DPI scale: GDI+ can inherit an existing MM_ANISOTROPIC mapping.
// Restoring after Graphics destruction preserves the caller's complete state.
inline void DrawGlyph(HDC dc, int id, RECT r, bool active, unsigned color,
                      bool disabled, float scale = 1.f) {
  using namespace Gdiplus;
  struct MappingGuard {
    HDC dc;
    int saved;
    explicit MappingGuard(HDC target) : dc(target), saved(SaveDC(target)) {
      if (saved) {
        SetMapMode(dc, MM_TEXT);
        SetWindowOrgEx(dc, 0, 0, nullptr);
        SetViewportOrgEx(dc, 0, 0, nullptr);
      }
    }
    ~MappingGuard() {
      if (saved)
        RestoreDC(dc, saved);
    }
  } mapping(dc);
  if (!mapping.saved)
    return;
  Graphics g(dc);
  g.SetPageUnit(UnitPixel);
  g.ScaleTransform(scale, scale);
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
  g.SetCompositingQuality(CompositingQualityHighQuality);
  const float x = (r.left + r.right) * 0.5f - 14.f;
  const float y = (r.top + r.bottom) * 0.5f - 14.f;
  const Color ink = disabled ? Color(255, 177, 188, 193)
                            : active ? Color(255, 12, 122, 111)
                                     : Color(255, 45, 62, 70);
  const Color pale = disabled ? Color(255, 238, 241, 242)
                             : active ? Color(255, 218, 243, 235)
                                      : Color(255, 242, 247, 248);
  const Color accent = disabled ? Color(255, 177, 188, 193)
                               : Color(255, 13, 145, 127);
  Pen stroke(ink, 1.8f), accentStroke(accent, 1.8f);
  for (Pen *pen : {&stroke, &accentStroke}) {
    pen->SetStartCap(LineCapRound);
    pen->SetEndCap(LineCapRound);
    pen->SetLineJoin(LineJoinRound);
  }
  SolidBrush fill(pale), accentFill(accent);
  auto point = [&](float px, float py) { return PointF(x + px, y + py); };
  auto line = [&](float ax, float ay, float bx, float by) {
    g.DrawLine(&stroke, point(ax, ay), point(bx, by));
  };
  auto rounded = [&](float px, float py, float w, float h, float radius,
                     Brush *brush) {
    GraphicsPath path;
    const float d = radius * 2;
    path.AddArc(x + px, y + py, d, d, 180, 90);
    path.AddArc(x + px + w - d, y + py, d, d, 270, 90);
    path.AddArc(x + px + w - d, y + py + h - d, d, d, 0, 90);
    path.AddArc(x + px, y + py + h - d, d, d, 90, 90);
    path.CloseFigure();
    if (brush)
      g.FillPath(brush, &path);
    g.DrawPath(&stroke, &path);
  };
  auto polygon = [&](const PointF *points, int count, Brush *brush) {
    GraphicsPath path;
    path.AddPolygon(points, count);
    if (brush)
      g.FillPath(brush, &path);
    g.DrawPath(&stroke, &path);
  };
  switch (id) {
  case 0: {
    const PointF points[] = {point(5, 3), point(5, 23), point(10, 18),
                             point(14, 25), point(18, 23), point(14, 16),
                             point(22, 16)};
    polygon(points, 7, &fill);
    break;
  }
  case 1: {
    const PointF body[] = {point(6, 17), point(19, 4), point(24, 9), point(11, 22)};
    polygon(body, 4, &fill);
    const PointF nib[] = {point(6, 17), point(11, 22), point(4, 24)};
    polygon(nib, 3, &fill);
    line(16, 7, 21, 12);
    line(4, 24, 6, 23.4f);
    break;
  }
  case 11: {
    const BYTE red = static_cast<BYTE>((color >> 16) & 255);
    const BYTE green = static_cast<BYTE>((color >> 8) & 255);
    const BYTE blue = static_cast<BYTE>(color & 255);
    SolidBrush marker(disabled ? pale : Color(255, BYTE((red + 510) / 3),
                                               BYTE((green + 510) / 3),
                                               BYTE((blue + 510) / 3)));
    const PointF body[] = {point(13, 3), point(25, 15), point(17, 23), point(5, 11)};
    polygon(body, 4, &marker);
    line(10, 6, 22, 18);
    const PointF nib[] = {point(5, 11), point(11, 17), point(7, 21), point(2, 21)};
    polygon(nib, 4, &fill);
    line(3, 25, 13, 25);
    break;
  }
  case 2: {
    const PointF body[] = {point(4, 17), point(15, 5), point(24, 14),
                           point(15, 24), point(10, 24)};
    polygon(body, 5, &fill);
    line(9, 12, 19, 20);
    line(18, 24, 25, 24);
    break;
  }
  case 32:
    rounded(3, 4, 15, 15, 2, &fill);
    g.FillEllipse(&fill, x + 12, y + 12, 13.f, 13.f);
    g.DrawEllipse(&accentStroke, x + 12, y + 12, 13.f, 13.f);
    break;
  case 6:
    line(4,22,24,6);
    g.FillEllipse(&accentFill,x+2,y+20,4.f,4.f);
    g.FillEllipse(&accentFill,x+22,y+4,4.f,4.f);
    break;
  case 12:
    line(4,23,24,5); line(14,5,24,5); line(24,5,24,15);
    break;
  case 3:
    rounded(7,8,14,17,2,&fill);
    line(5,8,23,8); line(11,4,17,4); line(12,12,12,21); line(16,12,16,21);
    break;
  case 35: {
    rounded(3,4,22,17,2,&fill);
    SolidBrush board(accent); g.FillRectangle(&board,x+5,y+6,9.f,13.f);
    line(14,22,14,25); line(8,26,20,26);
    break;
  }
  case 40: {
    FontFamily family(L"Segoe UI"); Font font(&family,18.f,FontStyleItalic,UnitPixel);
    SolidBrush brush(ink); StringFormat format;
    format.SetAlignment(StringAlignmentCenter); format.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(L"f(x)",-1,&font,RectF(x-1,y,30,28),&format,&brush);
    break;
  }
  case 41:
    rounded(3,5,6,20,1.5f,&fill); rounded(11,3,6,22,1.5f,&fill);
    line(20,5,25,23); line(24,4,28,22); line(20,5,24,4); line(25,23,28,22);
    line(5,10,7,10); line(13,8,15,8);
    break;
  case 42:
    rounded(5,2,18,24,3,&fill); rounded(8,5,12,6,1,&fill);
    for(int row=0;row<2;++row) for(int column=0;column<3;++column)
      g.FillEllipse(column==2?&accentFill:&fill,x+8.f+column*4.5f,y+15.f+row*5,2.5f,2.5f);
    line(9,16,9,16.2f); line(13.5f,16,13.5f,16.2f);
    line(9,21,9,21.2f); line(13.5f,21,13.5f,21.2f);
    break;
  case 14: {
    stroke.SetDashStyle(DashStyleDash);
    g.DrawEllipse(&stroke,x+3,y+3,22.f,17.f);
    stroke.SetDashStyle(DashStyleSolid);
    g.DrawArc(&stroke,x+4,y+16,9.f,10.f,30.f,275.f);
    line(8,24,15,27);
    break;
  }
  case 13:
    g.DrawEllipse(&accentStroke, x + 8, y + 8, 12.f, 12.f);
    g.FillEllipse(&accentFill, x + 11.5f, y + 11.5f, 5.f, 5.f);
    for (const auto &segment : {RectF(14, 2, 0, 3), RectF(14, 23, 0, 3),
                                RectF(2, 14, 3, 0), RectF(23, 14, 3, 0)})
      line(segment.X, segment.Y, segment.X + segment.Width,
           segment.Y + segment.Height);
    line(5, 5, 7, 7);
    line(21, 21, 23, 23);
    break;
  case 4:
  case 5: {
    const bool redo = id == 5;
    auto p = [&](float px, float py) { return point(redo ? 28 - px : px, py); };
    GraphicsPath path;
    path.AddBezier(p(22, 21), p(25, 7), p(12, 4), p(6, 12));
    g.DrawPath(&stroke, &path);
    const PointF arrow[] = {p(6, 6), p(6, 12), p(12, 12)};
    g.DrawLines(&stroke, arrow, 3);
    break;
  }
  case 26:
    rounded(3, 9, 22, 15, 3, &fill);
    rounded(9, 5, 10, 5, 1.5f, &fill);
    g.DrawEllipse(&stroke, x + 9.5f, y + 11.5f, 9.f, 9.f);
    g.FillEllipse(&accentFill, x + 21, y + 12, 2.f, 2.f);
    break;
  case 30:
    line(4, 7, 24, 7);
    line(4, 14, 24, 14);
    line(4, 21, 24, 21);
    rounded(7, 4, 5, 6, 1.8f, &fill);
    rounded(17, 11, 5, 6, 1.8f, &fill);
    rounded(10, 18, 5, 6, 1.8f, &fill);
    break;
  case 28: {
    // For this icon only, active may indicate the collapsed toolbar: expand.
    const PointF chevron[] = {point(7, active ? 11 : 17),
                              point(14, active ? 18 : 10),
                              point(21, active ? 11 : 17)};
    g.DrawLines(&stroke, chevron, 3);
    break;
  }
  default:
    break;
  }
  if (id == 1 || id == 11) {
    const Color selected = disabled ? Color(255, 177, 188, 193)
                                   : Color(color | 0xff000000U);
    SolidBrush dot(selected), halo(Color(255, 255, 255, 255));
    g.FillEllipse(&halo, x + 19, y + 19, 9.f, 9.f);
    g.FillEllipse(&dot, x + 20, y + 20, 7.f, 7.f);
    Pen rim(disabled ? pale : Color(255, 211, 222, 225), 0.8f);
    g.DrawEllipse(&rim, x + 20, y + 20, 7.f, 7.f);
  }
}
} // namespace inkUI
#endif
