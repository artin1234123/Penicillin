#ifndef PENICILLIN_CURSORS_WIN_H
#define PENICILLIN_CURSORS_WIN_H

#include "cursor_spec.h"
#include <array>
#include <vector>

namespace inkCursor {
// Owns only CreateIconIndirect results, never Windows' shared system cursors.
// Original DIB/mask bitmaps are deleted immediately after their copied cursor
// has been created. The cache retains at most six custom cursor handles.
class Cache {
  std::array<HICON, 7> cursors_{};
  unsigned attemptedDpi_ = 0, attemptedColor_ = 0, failures_ = 0;
  ULONGLONG retryAfter_ = 0;
  static void destroy(std::array<HICON, 7> &cursors) {
    for (auto &h : cursors) {
      if (h)
        DestroyIcon(h);
      h = nullptr;
    }
  }
  static HICON create(Kind kind, const Metrics &m, unsigned argb) {
    using namespace Gdiplus;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = m.size;
    bi.bmiHeader.biHeight = -m.size;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP colorBitmap =
        CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!colorBitmap || !bits) {
      if (colorBitmap)
        DeleteObject(colorBitmap);
      return nullptr;
    }
    // Monochrome scanlines are WORD aligned; all-zero AND mask, with alpha
    // transparency carried by the premultiplied 32-bit color bitmap.
    const int maskStride = ((m.size + 15) / 16) * 2;
    std::vector<BYTE> maskBits(maskStride * m.size, 0);
    HBITMAP mask = CreateBitmap(m.size, m.size, 1, 1, maskBits.data());
    if (!mask) {
      DeleteObject(colorBitmap);
      return nullptr;
    }
    bool painted = false;
    {
      Bitmap image(m.size, m.size, m.size * 4, PixelFormat32bppPARGB,
                   static_cast<BYTE *>(bits));
      Graphics g(&image);
      g.Clear(Color(0, 0, 0, 0));
      g.SetSmoothingMode(SmoothingModeAntiAlias);
      g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
      Matrix transform(m.scale, 0, 0, m.scale, m.hotX - 6 * m.scale,
                       m.hotY - 6 * m.scale);
      g.SetTransform(&transform);
      Pen outer(Color(255, 255, 255, 255), 4.5f),
          inner(Color(255, 25, 29, 34), 1.8f);
      outer.SetLineJoin(LineJoinRound);
      inner.SetLineJoin(LineJoinRound);
      outer.SetStartCap(LineCapRound);
      outer.SetEndCap(LineCapRound);
      inner.SetStartCap(LineCapRound);
      inner.SetEndCap(LineCapRound);
      auto outline = [&](GraphicsPath &path) {
        g.DrawPath(&outer, &path);
        g.DrawPath(&inner, &path);
      };
      if (kind == Kind::Pencil) {
        PointF pts[] = {{6, 6}, {10, 17}, {25, 32}, {32, 25}, {17, 10}};
        GraphicsPath body;
        body.AddPolygon(pts, 5);
        SolidBrush fill(Color(argb | 0xFF000000));
        g.FillPath(&fill, &body);
        outline(body);
        PointF nib[] = {{6, 6}, {10, 17}, {17, 10}};
        GraphicsPath tip;
        tip.AddPolygon(nib, 3);
        SolidBrush wood(Color(255, 255, 227, 172));
        g.FillPath(&wood, &tip);
        g.DrawPath(&inner, &tip);
        g.DrawLine(&inner, 22, 29, 29, 22);
      } else if (kind == Kind::Eraser) {
        PointF pts[] = {{13, 25}, {24, 14}, {35, 25}, {26, 34}, {22, 34}};
        GraphicsPath body;
        body.AddPolygon(pts, 5);
        SolidBrush fill(Color(255, 255, 150, 176));
        g.FillPath(&fill, &body);
        outline(body);
        g.DrawLine(&inner, 18, 20, 29, 31);
        g.DrawLine(&outer, 21, 36, 36, 36);
        g.DrawLine(&inner, 21, 36, 36, 36);
      } else {
        GraphicsPath shape;
        if (kind == Kind::Line)
          shape.AddLine(14, 33, 34, 13);
        else if (kind == Kind::Circle)
          shape.AddEllipse(15, 15, 20, 20);
        else if (kind == Kind::Square)
          shape.AddRectangle(RectF(15, 15, 20, 20));
        else if (kind == Kind::Rectangle)
          shape.AddRectangle(RectF(12, 19, 25, 14));
        outline(shape);
      }
      // Exact drawing point, not the geometric center of the tool illustration.
      Pen halo(Color(255, 255, 255, 255), 3.6f),
          cross(Color(255, 15, 20, 25), 1.2f);
      g.DrawLine(&halo, 2, 6, 10, 6);
      g.DrawLine(&halo, 6, 2, 6, 10);
      g.DrawLine(&cross, 2, 6, 10, 6);
      g.DrawLine(&cross, 6, 2, 6, 10);
      painted = image.GetLastStatus() == Ok && g.GetLastStatus() == Ok;
    }
    HICON result = nullptr;
    if (painted) {
      ICONINFO info{};
      info.fIcon = FALSE;
      info.xHotspot = m.hotX;
      info.yHotspot = m.hotY;
      info.hbmMask = mask;
      info.hbmColor = colorBitmap;
      result = CreateIconIndirect(&info);
    }
    DeleteObject(mask);
    DeleteObject(colorBitmap);
    return result;
  }

public:
  Cache() = default;
  Cache(const Cache &) = delete;
  Cache &operator=(const Cache &) = delete;
  ~Cache() { clear(); }
  void clear() {
    bool any = false;
    for (auto h : cursors_)
      any = any || h != nullptr;
    if (any)
      SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    destroy(cursors_);
    attemptedDpi_ = attemptedColor_ = failures_ = 0;
    retryAfter_ = 0;
  }
  HCURSOR get(ink::Tool tool, HWND window, unsigned color) {
    const Kind kind = forTool(tool);
    if (kind == Kind::Arrow)
      return LoadCursorW(nullptr, IDC_ARROW);
    unsigned dpi = GetDpiForWindow(window);
    if (!dpi)
      dpi = GetDpiForSystem();
    dpi = std::clamp(dpi, 96u, 384u);
    color |= 0xFF000000;
    const bool changed = dpi != attemptedDpi_ || color != attemptedColor_;
    if (changed ||
        (failures_ > 0 && failures_ < 3 && GetTickCount64() >= retryAfter_)) {
      if (changed)
        failures_ = 0;
      attemptedDpi_ = dpi;
      attemptedColor_ = color;
      std::array<HICON, 7> next{};
      bool ok = true;
      for (int i = 1; i <= 6; ++i) {
        next[i] = create(static_cast<Kind>(i), metrics(dpi), color);
        if (!next[i]) {
          ok = false;
          break;
        }
      }
      if (ok) {
        // Never destroy a cursor that is still selected by this UI thread.
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        destroy(cursors_);
        cursors_ = next;
        failures_ = 0;
        retryAfter_ = 0;
      } else {
        ++failures_;
        retryAfter_ = GetTickCount64() + 2000;
        destroy(next);
      } // Keep the prior complete cache on allocation failure.
    }
    HICON h = cursors_[static_cast<int>(kind)];
    return h ? reinterpret_cast<HCURSOR>(h) : LoadCursorW(nullptr, IDC_CROSS);
  }
};
} // namespace inkCursor
#endif
