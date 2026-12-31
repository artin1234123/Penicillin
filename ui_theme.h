#ifndef PENICILLIN_UI_THEME_H
#define PENICILLIN_UI_THEME_H
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <string>

namespace inkTheme {
constexpr COLORREF background = RGB(243,247,249);
constexpr COLORREF surface = RGB(255,255,255);
constexpr COLORREF textColor = RGB(28,44,53);
constexpr COLORREF muted = RGB(103,119,129);
constexpr COLORREF accent = RGB(0,151,145);
constexpr COLORREF accentSoft = RGB(222,245,241);
constexpr COLORREF border = RGB(218,228,231);
constexpr COLORREF danger = RGB(181,55,69);
inline int scale(int value, UINT dpi) { return MulDiv(value, static_cast<int>(dpi ? dpi : 96), 96); }
inline HFONT makeFont(UINT dpi, int logicalPx = 14, int weight = FW_NORMAL) {
  return CreateFontW(-scale(logicalPx,dpi),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
}
inline Gdiplus::Color color(COLORREF rgb, BYTE alpha = 255) {
  return {alpha,GetRValue(rgb),GetGValue(rgb),GetBValue(rgb)};
}
inline HBRUSH backgroundBrush() {
  static HBRUSH brush = CreateSolidBrush(background);
  return brush;
}
inline HBRUSH surfaceBrush() {
  static HBRUSH brush = CreateSolidBrush(surface);
  return brush;
}
inline void roundedRect(Gdiplus::Graphics &g, Gdiplus::RectF rect, COLORREF fill,
                        float radius = 10, COLORREF stroke = border, float lineWidth = 1) {
  using namespace Gdiplus;
  if (rect.Width <= 0 || rect.Height <= 0) return;
  radius = std::max(0.f,std::min(radius,std::min(rect.Width,rect.Height)*.5f));
  GraphicsPath path;
  if (radius <= 0) path.AddRectangle(rect);
  else {
    const float d = radius*2;
    path.AddArc(rect.X,rect.Y,d,d,180,90);
    path.AddArc(rect.GetRight()-d,rect.Y,d,d,270,90);
    path.AddArc(rect.GetRight()-d,rect.GetBottom()-d,d,d,0,90);
    path.AddArc(rect.X,rect.GetBottom()-d,d,d,90,90);
    path.CloseFigure();
  }
  SolidBrush brush(color(fill)); g.FillPath(&brush,&path);
  if (lineWidth > 0) { Pen pen(color(stroke),lineWidth); g.DrawPath(&pen,&path); }
}
inline void drawText(Gdiplus::Graphics &g, const wchar_t *label, Gdiplus::RectF rect,
                     float pixels, COLORREF ink = textColor, int weight = FW_NORMAL,
                     Gdiplus::StringAlignment align = Gdiplus::StringAlignmentNear) {
  using namespace Gdiplus;
  FontFamily family(L"Segoe UI");
  Font font(&family,pixels,weight >= FW_SEMIBOLD ? FontStyleBold : FontStyleRegular,UnitPixel);
  StringFormat format; format.SetAlignment(align); format.SetLineAlignment(StringAlignmentCenter);
  format.SetTrimming(StringTrimmingEllipsisCharacter);
  format.SetFormatFlags(StringFormatFlagsNoWrap);
  SolidBrush brush(color(ink));
  g.DrawString(label,-1,&font,rect,&format,&brush);
}
inline LRESULT controlColors(UINT message, WPARAM w) {
  HDC dc = reinterpret_cast<HDC>(w);
  SetTextColor(dc,textColor);
  if (message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX) {
    SetBkColor(dc,surface); return reinterpret_cast<LRESULT>(surfaceBrush());
  }
  SetBkMode(dc,TRANSPARENT); SetBkColor(dc,background);
  return reinterpret_cast<LRESULT>(backgroundBrush());
}
inline void drawButton(const DRAWITEMSTRUCT &item, UINT dpi,
                       bool accentButton = false, bool selected = false) {
  using namespace Gdiplus;
  const int saved = SaveDC(item.hDC); SetMapMode(item.hDC,MM_TEXT);
  Graphics g(item.hDC); g.SetSmoothingMode(SmoothingModeAntiAlias);
  const float s = (dpi ? dpi : 96)/96.f;
  const bool disabled = (item.itemState & ODS_DISABLED) != 0;
  const bool pressed = (item.itemState & ODS_SELECTED) != 0;
  const bool hovered = (item.itemState & ODS_HOTLIGHT) != 0;
  COLORREF fill = accentButton ? accent : selected ? accentSoft : surface;
  if (hovered && !pressed) fill = accentButton ? RGB(0,139,134) : selected ? RGB(208,239,233) : RGB(235,247,245);
  if (pressed) fill = accentButton ? RGB(0,125,121) : RGB(208,235,231);
  if (disabled) fill = background;
  SolidBrush canvas(color(background));
  g.FillRectangle(&canvas,static_cast<int>(item.rcItem.left),static_cast<int>(item.rcItem.top),
                  static_cast<int>(item.rcItem.right-item.rcItem.left),static_cast<int>(item.rcItem.bottom-item.rcItem.top));
  const RectF rect(static_cast<float>(item.rcItem.left)+s,static_cast<float>(item.rcItem.top)+s,
                   static_cast<float>(item.rcItem.right-item.rcItem.left)-2*s,
                   static_cast<float>(item.rcItem.bottom-item.rcItem.top)-2*s);
  roundedRect(g,rect,fill,8*s,selected || accentButton ? accent : border,s);
  wchar_t label[256]{}; GetWindowTextW(item.hwndItem,label,256);
  drawText(g,label,rect,14*s,disabled ? muted : accentButton ? surface : selected ? accent : textColor,
           accentButton || selected ? FW_SEMIBOLD : FW_NORMAL,StringAlignmentCenter);
  if (item.itemState & ODS_FOCUS) {
    RECT focus=item.rcItem; InflateRect(&focus,-scale(5,dpi),-scale(5,dpi)); DrawFocusRect(item.hDC,&focus);
  }
  RestoreDC(item.hDC,saved);
}
inline LRESULT drawTrackbar(NMCUSTOMDRAW &item, UINT dpi) {
  if (item.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
  if (item.dwDrawStage != CDDS_ITEMPREPAINT) return CDRF_DODEFAULT;
  using namespace Gdiplus;
  Graphics g(item.hdc); g.SetSmoothingMode(SmoothingModeAntiAlias);
  const float s=(dpi ? dpi : 96)/96.f;
  if (item.dwItemSpec == TBCD_CHANNEL) {
    RectF r(static_cast<float>(item.rc.left),static_cast<float>(item.rc.top),
            static_cast<float>(item.rc.right-item.rc.left),static_cast<float>(item.rc.bottom-item.rc.top));
    r.Y += (r.Height-5*s)*.5f; r.Height=5*s;
    roundedRect(g,r,border,2.5f*s,border,0);
    const auto lo=SendMessageW(item.hdr.hwndFrom,TBM_GETRANGEMIN,0,0);
    const auto hi=SendMessageW(item.hdr.hwndFrom,TBM_GETRANGEMAX,0,0);
    const auto pos=SendMessageW(item.hdr.hwndFrom,TBM_GETPOS,0,0);
    if (hi > lo) { r.Width*=static_cast<float>(pos-lo)/static_cast<float>(hi-lo); roundedRect(g,r,accent,2.5f*s,accent,0); }
    return CDRF_SKIPDEFAULT;
  }
  if (item.dwItemSpec == TBCD_THUMB) {
    const float x=(item.rc.left+item.rc.right)*.5f,y=(item.rc.top+item.rc.bottom)*.5f;
    SolidBrush fill(color(accent)); g.FillEllipse(&fill,x-8*s,y-8*s,16*s,16*s);
    Pen ring(color(surface),2*s); g.DrawEllipse(&ring,x-6*s,y-6*s,12*s,12*s);
    return CDRF_SKIPDEFAULT;
  }
  return CDRF_DODEFAULT;
}
} // namespace inkTheme
#endif
