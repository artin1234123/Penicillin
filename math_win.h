#ifndef PENICILLIN_MATH_WIN_H
#define PENICILLIN_MATH_WIN_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#include "core.h"
#include "math_core.h"
#include "ui_theme.h"
#include "ink_render.h"

namespace mathUI {
namespace detail {
inline inkMath::AngleMode &angleMode() {
  static inkMath::AngleMode value = inkMath::AngleMode::Radians;
  return value;
}
inline double &answer() { static double value = 0; return value; }
inline std::wstring wide(const std::string &text) { return {text.begin(), text.end()}; }
inline std::wstring textOf(HWND control) {
  const int length = GetWindowTextLengthW(control);
  if (length < 0 || length > static_cast<int>(inkMath::maxInputLength)) return L"";
  std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
  GetWindowTextW(control, &text[0], length + 1);
  text.resize(static_cast<std::size_t>(length));
  return text;
}
inline bool asciiExpression(const std::wstring &text, std::string &result) {
  result.clear();
  for (wchar_t c : text) {
    if (c >= L'\u06F0' && c <= L'\u06F9') c = static_cast<wchar_t>(L'0' + c - L'\u06F0');
    if (c >= L'\u0660' && c <= L'\u0669') c = static_cast<wchar_t>(L'0' + c - L'\u0660');
    if (c == L'\u066B') c = L'.';
    if (c == L'\u2212') c = L'-';
    if (c == L'\u00D7') c = L'*';
    if (c == L'\u00F7') c = L'/';
    if (c == L'\u03C0') { result += "pi"; continue; }
    if (c == L'\u00B2') { result += "^2"; continue; }
    if (c == L'\u00B3') { result += "^3"; continue; }
    if (c < 0 || c > 127) return false;
    result += static_cast<char>(c);
  }
  return result.size() <= inkMath::maxInputLength;
}

class Dialog {
public:
  Dialog(HWND owner, HINSTANCE instance, UINT dpi)
      : owner_(owner), instance_(instance), dpi_(dpi ? dpi : 96) {}
  virtual ~Dialog() = default;
  // Construction is separate from showing the modal window. Native tests can
  // exercise the real controls and callbacks without displaying a window.
  HWND createWindow(const wchar_t *title, int width, int height) {
    if (window_) return window_;
    WNDCLASSW wc{};
    wc.lpfnWndProc = procedure;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = inkTheme::backgroundBrush();
    wc.lpszClassName = L"Penicillin.MathDialog.v15";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    MONITORINFO monitor{}; monitor.cbSize = sizeof(monitor);
    RECT work{};
    if (GetMonitorInfoW(MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST), &monitor))
      work = monitor.rcWork;
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    dpi_ = fittedDpi(dpi_, width, height, work);
    RECT rect{0, 0, scale(width), scale(height)};
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    AdjustWindowRectEx(&rect, style, FALSE, WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT);
    const int outerWidth = rect.right - rect.left, outerHeight = rect.bottom - rect.top;
    HWND dialog = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT | WS_EX_TOPMOST,
        wc.lpszClassName, title, style,
        work.left + std::max(0, static_cast<int>(work.right - work.left - outerWidth) / 2),
        work.top + std::max(0, static_cast<int>(work.bottom - work.top - outerHeight) / 2),
        outerWidth, outerHeight, owner_, nullptr, instance_, this);
    return dialog;
  }
  static UINT fittedDpi(UINT requested, int width, int height, const RECT &work) {
    // Round down so an almost-fitting DPI never pushes the footer beyond the
    // monitor work area. MulDiv rounds to the nearest integer instead.
    const int fit = static_cast<int>(std::min(
        static_cast<long long>(work.right - work.left) * 96 / (width + 30),
        static_cast<long long>(work.bottom - work.top) * 96 / (height + 65)));
    return std::min(requested ? requested : 96, static_cast<UINT>(std::max(48, fit)));
  }
  bool run(const wchar_t *title, int width, int height) {
    HWND dialog = createWindow(title, width, height);
    if (!dialog) return false;
    const bool wasEnabled = IsWindowEnabled(owner_) != FALSE;
    EnableWindow(owner_, FALSE);
    ShowWindow(dialog, SW_SHOW);
    SetForegroundWindow(dialog);
    if (firstFocus_) SetFocus(firstFocus_);
    MSG message{};
    bool quit = false;
    int quitCode = 0;
    while (IsWindow(dialog)) {
      const BOOL next = GetMessageW(&message, nullptr, 0, 0);
      if (next <= 0) {
        quit = next == 0; quitCode = static_cast<int>(message.wParam);
        DestroyWindow(dialog); break;
      }
      if (routeKey(message)) continue;
      if (!IsDialogMessageW(dialog, &message)) {
        TranslateMessage(&message); DispatchMessageW(&message);
      }
    }
    if (wasEnabled && IsWindow(owner_)) EnableWindow(owner_, TRUE);
    if (IsWindow(owner_)) SetForegroundWindow(owner_);
    if (quit) PostQuitMessage(quitCode);
    return accepted_ && !quit;
  }
protected:
  HWND owner_ = nullptr, window_ = nullptr, firstFocus_ = nullptr;
  HINSTANCE instance_ = nullptr;
  UINT dpi_ = 96;
  HFONT font_ = nullptr;
  bool accepted_ = false;
  struct FontEntry { int pixels, weight; HFONT handle; };
  std::vector<FontEntry> fonts_;
  int scale(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }
  HWND control(const wchar_t *type, const wchar_t *text, DWORD style,
               int x, int y, int width, int height, int id = 0) {
    HWND result = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style,
        scale(x), scale(y), scale(width), scale(height), window_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
    SendMessageW(result, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    if (std::wcscmp(type, L"EDIT") == 0)
      SendMessageW(result, EM_SETLIMITTEXT, inkMath::maxInputLength, 0);
    return result;
  }
  HWND edit(const wchar_t *text, int x, int y, int width, int height, int id,
            int pixels = 16, DWORD extra = 0) {
    HWND result = control(L"EDIT", text, WS_TABSTOP | ES_AUTOHSCROLL | ES_NOHIDESEL | extra,
                            x, y, width, height, id);
    useFont(result, pixels);
    SendMessageW(result, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(scale(2), scale(2)));
    return result;
  }
  HWND button(const wchar_t *text, int x, int y, int width, int height, int id) {
    HWND result = control(L"BUTTON", text, WS_TABSTOP | BS_OWNERDRAW,
                            x, y, width, height, id);
    SetWindowSubclass(result, hoverButton, 1, 0);
    return result;
  }
  void useFont(HWND control, int pixels, int weight = FW_NORMAL) {
    HFONT font = nullptr;
    for (const auto &entry : fonts_)
      if (entry.pixels == pixels && entry.weight == weight) font = entry.handle;
    if (!font) {
      font = inkTheme::makeFont(dpi_, pixels, weight);
      fonts_.push_back({pixels, weight, font});
    }
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
  }
  void redraw() { InvalidateRect(window_, nullptr, FALSE); }
  void card(Gdiplus::Graphics &g, float x, float y, float width, float height, float radius = 16) {
    inkTheme::roundedRect(g, {x, y, width, height}, inkTheme::surface, radius);
  }
  void inputFrame(Gdiplus::Graphics &g, float x, float y, float width, float height, bool enabled = true) {
    inkTheme::roundedRect(g, {x, y, width, height}, inkTheme::surface, 8,
                          enabled ? inkTheme::border : RGB(231,237,239));
  }
  void heading(Gdiplus::Graphics &g, const wchar_t *title, const wchar_t *subtitle) {
    inkTheme::drawText(g, title, {24, 16, 440, 34}, 26, inkTheme::textColor, FW_SEMIBOLD);
    inkTheme::drawText(g, subtitle, {24, 52, 520, 24}, 12, inkTheme::muted);
  }
  void close(bool accepted = false) { accepted_ = accepted; DestroyWindow(window_); }
  virtual void build() = 0;
  virtual void command(int id, int notification) = 0;
  virtual void paint(Gdiplus::Graphics &) {}
  virtual void timer(UINT_PTR) {}
  virtual bool selected(int) const { return false; }
  virtual bool emphasized(int id) const { return id == IDOK; }
  virtual COLORREF textColor(HWND) const { return inkTheme::textColor; }
  virtual bool arrowKey(WPARAM) { return false; }
  virtual void drawButton(DRAWITEMSTRUCT item) {
    if (GetPropW(item.hwndItem, L"BzMath.Hover")) item.itemState |= ODS_HOTLIGHT;
    inkTheme::drawButton(item, dpi_, emphasized(static_cast<int>(item.CtlID)), selected(static_cast<int>(item.CtlID)));
  }
public:
  // Shared by the modal loop and hidden native tests; only local dialog keys.
  bool routeKey(const MSG &message) {
    if (message.message != WM_KEYDOWN || !window_ ||
        (message.hwnd != window_ && !IsChild(window_, message.hwnd))) return false;
    if (message.wParam == VK_ESCAPE) { close(); return true; }
    if (message.wParam == VK_RETURN && !(GetKeyState(VK_CONTROL) & 0x8000) &&
        !(GetKeyState(VK_MENU) & 0x8000)) { command(IDOK, BN_CLICKED); return true; }
    return arrowKey(message.wParam);
  }
private:
  void paintClient(HDC dc) {
    RECT client{}; GetClientRect(window_, &client);
    FillRect(dc, &client, inkTheme::backgroundBrush());
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.ScaleTransform(dpi_ / 96.f, dpi_ / 96.f);
    paint(graphics);
  }
  static LRESULT CALLBACK hoverButton(HWND window, UINT message, WPARAM w, LPARAM l,
                                      UINT_PTR id, DWORD_PTR) {
    if (message == WM_MOUSEMOVE && !GetPropW(window, L"BzMath.Hover")) {
      SetPropW(window, L"BzMath.Hover", reinterpret_cast<HANDLE>(1));
      TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
      TrackMouseEvent(&track); InvalidateRect(window, nullptr, FALSE);
    } else if (message == WM_MOUSELEAVE) {
      RemovePropW(window, L"BzMath.Hover"); InvalidateRect(window, nullptr, FALSE);
    } else if (message == WM_NCDESTROY) {
      RemovePropW(window, L"BzMath.Hover"); RemoveWindowSubclass(window, hoverButton, id);
    }
    return DefSubclassProc(window, message, w, l);
  }
  static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    auto self = reinterpret_cast<Dialog *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
      self = static_cast<Dialog *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
      self->window_ = window;
      SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self) return DefWindowProcW(window, message, w, l);
    switch (message) {
    case WM_CREATE:
      self->font_ = inkTheme::makeFont(self->dpi_, 14);
      self->build(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PRINTCLIENT:
      if (w) self->paintClient(reinterpret_cast<HDC>(w));
      return 0;
    case WM_PAINT: {
      PAINTSTRUCT ps{}; HDC dc = BeginPaint(window, &ps);
      self->paintClient(dc);
      EndPaint(window, &ps); return 0;
    }
    case WM_DRAWITEM:
      if (l) { self->drawButton(*reinterpret_cast<DRAWITEMSTRUCT *>(l)); return TRUE; }
      return FALSE;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
      HWND control = reinterpret_cast<HWND>(l);
      HDC dc = reinterpret_cast<HDC>(w);
      wchar_t kind[16]{}; GetClassNameW(control, kind, 16);
      const bool edit = std::wcscmp(kind, L"Edit") == 0;
      SetTextColor(dc, IsWindowEnabled(control) ? self->textColor(control) : inkTheme::muted);
      SetBkColor(dc, edit ? inkTheme::surface : inkTheme::background);
      return reinterpret_cast<LRESULT>(edit ? inkTheme::surfaceBrush() : inkTheme::backgroundBrush());
    }
    case WM_TIMER: self->timer(w); return 0;
    case WM_COMMAND:
      if (LOWORD(w) == IDCANCEL) self->close();
      else self->command(LOWORD(w), HIWORD(w));
      return 0;
    case WM_CLOSE: self->close(); return 0;
    case WM_NCDESTROY:
      if (self->font_) DeleteObject(self->font_);
      for (const auto &font : self->fonts_) if (font.handle) DeleteObject(font.handle);
      self->fonts_.clear();
      self->font_ = nullptr; self->window_ = nullptr;
      SetWindowLongPtrW(window, GWLP_USERDATA, 0); break;
    }
    return DefWindowProcW(window, message, w, l);
  }
};

inline void setMode(HWND rad, HWND deg) {
  InvalidateRect(rad, nullptr, FALSE);
  InvalidateRect(deg, nullptr, FALSE);
}
inline bool compileControl(HWND edit, inkMath::Expression &expression, std::string &error) {
  std::string ascii;
  if (!asciiExpression(textOf(edit), ascii)) {
    error = "Use supported mathematical symbols, numbers and function names."; return false;
  }
  return expression.parse(ascii, error);
}
inline bool constantControl(HWND edit, double &value, std::string &error) {
  inkMath::Expression expression;
  if (!compileControl(edit, expression, error)) return false;
  if (expression.usesX()) { error = "Ranges cannot contain x."; return false; }
  const auto result = expression.evaluate(0, angleMode(), answer());
  if (!result.ok) { error = result.error; return false; }
  value = result.value; return true;
}

class GraphDialog final : public Dialog {
public:
  GraphDialog(HWND owner, HINSTANCE instance, UINT dpi, unsigned color, float width,
              ink::LinePattern pattern = ink::LinePattern::Solid)
      : Dialog(owner, instance, dpi), color_(color), width_(std::clamp(width, 1.f, 80.f)), pattern_(pattern) {}
  std::vector<ink::Stroke> result;
protected:
  enum : int { expressionId = 400, xminId, xmaxId, yminId, ymaxId, autoId, axesId, radId, degId, statusId };
  HWND expression_ = nullptr, xmin_ = nullptr, xmax_ = nullptr, ymin_ = nullptr, ymax_ = nullptr;
  HWND automatic_ = nullptr, axes_ = nullptr, rad_ = nullptr, deg_ = nullptr, error_ = nullptr;
  unsigned color_;
  float width_;
  ink::LinePattern pattern_;
  bool automaticY_ = true, showAxes_ = true, ready_ = false, statusError_ = false;
  inkMath::Plot preview_;
  inkMath::PlotOptions previewOptions_;
  void build() override {
    rad_ = button(L"RAD", 596, 24, 64, 34, radId);
    deg_ = button(L"DEG", 664, 24, 64, 34, degId);
    expression_ = edit(L"x^2", 44, 130, 672, 30, expressionId, 21);
    xmin_ = edit(L"-5", 54, 248, 104, 26, xminId);
    xmax_ = edit(L"5", 200, 248, 114, 26, xmaxId);
    automatic_ = button(L"Auto Y", 44, 292, 126, 34, autoId);
    axes_ = button(L"Axes on", 182, 292, 142, 34, axesId);
    ymin_ = edit(L"-5", 54, 364, 104, 26, yminId);
    ymax_ = edit(L"25", 200, 364, 114, 26, ymaxId);
    EnableWindow(ymin_, FALSE); EnableWindow(ymax_, FALSE);
    setMode(rad_, deg_);
    error_ = control(L"STATIC", L"", 0, 24, 466, 712, 34, statusId);
    useFont(error_, 12);
    button(L"Cancel", 484, 508, 112, 36, IDCANCEL);
    button(L"Add graph", 608, 508, 128, 36, IDOK);
    firstFocus_ = expression_;
    SendMessageW(expression_, EM_SETSEL, 0, -1);
    ready_ = true;
    updatePreview();
  }
  bool selected(int id) const override {
    return (id == radId && angleMode() == inkMath::AngleMode::Radians) ||
           (id == degId && angleMode() == inkMath::AngleMode::Degrees) ||
           (id == autoId && automaticY_) || (id == axesId && showAxes_);
  }
  COLORREF textColor(HWND control) const override {
    return control == error_ ? (statusError_ ? inkTheme::danger : inkTheme::muted) : inkTheme::textColor;
  }
  bool arrowKey(WPARAM key) override {
    if ((GetFocus() == rad_ || GetFocus() == deg_) && (key == VK_LEFT || key == VK_RIGHT)) {
      command(key == VK_LEFT ? radId : degId, BN_CLICKED); return true;
    }
    return false;
  }
  void paint(Gdiplus::Graphics &g) override {
    using namespace Gdiplus;
    heading(g, L"Graph", L"Preview a function, then add it to your canvas.");
    roundedMode(g);
    card(g, 24, 90, 712, 88);
    inkTheme::drawText(g, L"FUNCTION  y = f(x)", {44, 104, 300, 20}, 11, inkTheme::muted, FW_SEMIBOLD);
    card(g, 24, 198, 320, 254);
    inkTheme::drawText(g, L"X MIN", {44, 216, 124, 20}, 11, inkTheme::muted, FW_SEMIBOLD);
    inkTheme::drawText(g, L"X MAX", {190, 216, 134, 20}, 11, inkTheme::muted, FW_SEMIBOLD);
    inputFrame(g, 44, 240, 124, 40); inputFrame(g, 190, 240, 134, 40);
    inkTheme::drawText(g, L"Y MIN", {44, 332, 124, 20}, 11, inkTheme::muted, FW_SEMIBOLD);
    inkTheme::drawText(g, L"Y MAX", {190, 332, 134, 20}, 11, inkTheme::muted, FW_SEMIBOLD);
    inputFrame(g, 44, 356, 124, 40, !automaticY_); inputFrame(g, 190, 356, 134, 40, !automaticY_);
    inkTheme::drawText(g, automaticY_ ? L"Auto Y trims extreme values near poles." : L"Set the visible vertical range.",
                       {44, 414, 280, 22}, 11, inkTheme::muted);
    card(g, 364, 198, 372, 254);
    inkTheme::drawText(g, L"PREVIEW", {388, 210, 324, 20}, 11, inkTheme::muted, FW_SEMIBOLD);
    const RectF plot(388, 240, 324, 164);
    const auto previewState = g.Save();
    g.SetClip(plot, CombineModeIntersect);
    const Color inkColor(color_);
    const bool darkPreview = 3 * inkColor.GetR() + 6 * inkColor.GetG() + inkColor.GetB() > 1850;
    if (darkPreview && preview_.ok) {
      SolidBrush background(Color(255, 31, 44, 58));
      g.FillRectangle(&background, plot);
    }
    Pen grid(inkTheme::color(darkPreview && preview_.ok ? RGB(53,70,83) : RGB(234,239,241)), 1);
    for (int i = 0; i <= 4; ++i) {
      const float x = plot.X + plot.Width * i / 4, y = plot.Y + plot.Height * i / 4;
      g.DrawLine(&grid, x, plot.Y, x, plot.GetBottom());
      g.DrawLine(&grid, plot.X, y, plot.GetRight(), y);
    }
    if (preview_.ok) {
      Pen axis(inkTheme::color(RGB(168,184,191)), 1);
      if (showAxes_ && preview_.ymin <= 0 && preview_.ymax >= 0) {
        const float y = plot.Y + plot.Height * static_cast<float>(preview_.ymax / (preview_.ymax - preview_.ymin));
        g.DrawLine(&axis, plot.X, y, plot.GetRight(), y);
      }
      if (showAxes_ && previewOptions_.xmin <= 0 && previewOptions_.xmax >= 0) {
        const float x = plot.X + plot.Width * static_cast<float>(-previewOptions_.xmin / (previewOptions_.xmax - previewOptions_.xmin));
        g.DrawLine(&axis, x, plot.Y, x, plot.GetBottom());
      }
      for (const auto &path : preview_.paths) {
        ink::Stroke curve{ink::Tool::Polyline, color_, std::max(1.f, width_ * .5f), {}};
        curve.style.pattern = pattern_;
        curve.points.reserve(path.size());
        for (const auto &point : path)
          curve.points.push_back({plot.X + plot.Width * static_cast<float>(point.x),
                                   plot.Y + plot.Height * static_cast<float>(point.y)});
        if (curve.points.size() >= 2) inkRender::DrawStroke(g, curve);
      }
    }
    g.Restore(previewState);
    if (preview_.ok) {
      const std::wstring bounds = L"y: " + wide(inkMath::formatNumber(preview_.ymin)) +
                                   L"  to  " + wide(inkMath::formatNumber(preview_.ymax));
      inkTheme::drawText(g, bounds.c_str(), {388, 416, 324, 22}, 11, inkTheme::muted);
    } else {
      inkTheme::drawText(g, L"Complete a valid expression to preview", plot, 12,
                         inkTheme::muted, FW_NORMAL, StringAlignmentCenter);
    }
    inkTheme::drawText(g, L"Try x^2, sin(x), sqrt(x) or 1/x", {24, 514, 420, 24}, 12, inkTheme::muted);
  }
  void roundedMode(Gdiplus::Graphics &g) {
    inkTheme::roundedRect(g, {590, 18, 144, 46}, RGB(232,240,241), 12, RGB(232,240,241), 0);
  }
  void command(int id, int notification) override {
    if (!ready_) return;
    if (notification == EN_CHANGE && id >= expressionId && id <= ymaxId) {
      SetTimer(window_, 1, 220, nullptr); return;
    }
    if (id == autoId) {
      automaticY_ = !automaticY_;
      SetWindowTextW(automatic_, automaticY_ ? L"Auto Y" : L"Manual Y");
      EnableWindow(ymin_, !automaticY_); EnableWindow(ymax_, !automaticY_);
      updatePreview();
    } else if (id == axesId) {
      showAxes_ = !showAxes_;
      SetWindowTextW(axes_, showAxes_ ? L"Axes on" : L"Axes off"); redraw();
    } else if (id == radId || id == degId) {
      angleMode() = id == radId ? inkMath::AngleMode::Radians : inkMath::AngleMode::Degrees;
      setMode(rad_, deg_); updatePreview();
    } else if (id == IDOK) plot();
  }
  void timer(UINT_PTR id) override { if (id == 1) { KillTimer(window_, 1); updatePreview(); } }
  bool updatePreview() {
    KillTimer(window_, 1);
    inkMath::Expression expression;
    std::string error;
    inkMath::PlotOptions options;
    options.mode = angleMode(); options.ans = answer();
    options.automaticY = automaticY_;
    if (!compileControl(expression_, expression, error) ||
        !constantControl(xmin_, options.xmin, error) ||
        !constantControl(xmax_, options.xmax, error) ||
        (!options.automaticY && (!constantControl(ymin_, options.ymin, error) ||
                                 !constantControl(ymax_, options.ymax, error)))) {
      preview_ = {}; statusError_ = true;
      SetWindowTextW(error_, wide(error).c_str()); redraw(); return false;
    }
    previewOptions_ = options;
    preview_ = inkMath::sampleGraph(expression, options);
    statusError_ = !preview_.ok;
    SetWindowTextW(error_, preview_.ok ? L"The graph will be selected so you can move or resize it."
                                      : wide(preview_.error).c_str());
    redraw();
    return preview_.ok;
  }
  void plot() {
    if (!updatePreview()) return;
    const auto &graph = preview_;
    const auto &options = previewOptions_;
    const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    const float width = static_cast<float>(std::max(10, std::min(520, sw - 40)));
    const float height = static_cast<float>(std::max(10, std::min(350, sh - 40)));
    const float left = (sw - width) * 0.5f, top = (sh - height) * 0.5f;
    std::vector<ink::Stroke> next;
    auto line = [&](float x1, float y1, float x2, float y2) {
      next.push_back({ink::Tool::Line, 0xC0788594, 1.5f, {{x1, y1}, {x2, y2}}});
    };
    if (showAxes_) {
      if (graph.ymin <= 0 && graph.ymax >= 0) {
        const float y = top + height * static_cast<float>(graph.ymax / (graph.ymax - graph.ymin));
        line(left, y, left + width, y);
        line(left + width, y, left + width - 7, y - 4);
        line(left + width, y, left + width - 7, y + 4);
      }
      if (options.xmin <= 0 && options.xmax >= 0) {
        const float x = left + width * static_cast<float>(-options.xmin / (options.xmax - options.xmin));
        line(x, top, x, top + height);
        line(x, top, x - 4, top + 7);
        line(x, top, x + 4, top + 7);
      }
    }
    for (const auto &path : graph.paths) {
      ink::Stroke stroke{ink::Tool::Polyline, color_, width_, {}};
      stroke.style.pattern = pattern_;
      stroke.points.reserve(path.size());
      for (const auto &point : path)
        stroke.points.push_back({left + width * static_cast<float>(point.x),
                                  top + height * static_cast<float>(point.y)});
      next.push_back(std::move(stroke));
    }
    result = std::move(next);
    close(true);
  }
};

enum class KeyStyle { Scientific, Number, Operator, Utility, Equals };
struct CalculatorButton {
  const wchar_t *label;
  const wchar_t *insert;
  KeyStyle style = KeyStyle::Scientific;
};
inline const std::vector<CalculatorButton> &calculatorButtons() {
  static const std::vector<CalculatorButton> buttons = {
      {L"sin",L"sin("},{L"cos",L"cos("},{L"tan",L"tan("},{L"asin",L"asin("},
      {L"acos",L"acos("},{L"atan",L"atan("},
      {L"sinh",L"sinh("},{L"cosh",L"cosh("},{L"tanh",L"tanh("},{L"\u221A",L"sqrt("},
      {L"abs",L"abs("},{L"ln",L"ln("},
      {L"log10",L"log("},{L"log2",L"log2("},{L"exp",L"exp("},
      {L"x^y",L"^"},{L"x\u00B2",L"^2"},{L"x!",L"!"},
      {L"(",L"("},{L")",L")"},{L"\u03C0",L"pi"},{L"e",L"e"},
      {L"mod",L"mod("},{L"1/x",L"1/("},
      {L"floor",L"floor("},{L"ceil",L"ceil("},{L"round",L"round("},
      {L"cbrt",L"cbrt("},{L"nCr",L"ncr("},{L"nPr",L"npr("},
      {L"AC",L"CLEAR",KeyStyle::Utility},{L"\u232B",L"BACK",KeyStyle::Utility},
      {L"Ans",L"Ans",KeyStyle::Utility},{L"\u00F7",L"/",KeyStyle::Operator},
      {L"7",L"7",KeyStyle::Number},{L"8",L"8",KeyStyle::Number},
      {L"9",L"9",KeyStyle::Number},{L"\u00D7",L"*",KeyStyle::Operator},
      {L"4",L"4",KeyStyle::Number},{L"5",L"5",KeyStyle::Number},
      {L"6",L"6",KeyStyle::Number},{L"-",L"-",KeyStyle::Operator},
      {L"1",L"1",KeyStyle::Number},{L"2",L"2",KeyStyle::Number},
      {L"3",L"3",KeyStyle::Number},{L"+",L"+",KeyStyle::Operator},
      {L"0",L"0",KeyStyle::Number},{L".",L".",KeyStyle::Number},
      {L",",L",",KeyStyle::Utility},{L"=",L"EQUAL",KeyStyle::Equals}};
  return buttons;
}

class QuadraticDialog final : public Dialog {
public:
  QuadraticDialog(HWND owner, HINSTANCE instance, UINT dpi) : Dialog(owner, instance, dpi) {}
  const std::wstring &copyText() const { return resultText_; }
protected:
  enum : int { aId = 800, bId, cId, resultId, statusId, copyId, clearId };
  HWND coefficients_[3]{}, result_ = nullptr, status_ = nullptr, copy_ = nullptr;
  bool ready_ = false, error_ = false;
  std::wstring resultText_;
  void build() override {
    const wchar_t *labels[] = {L"&a  (x\u00b2 coefficient)", L"&b  (x coefficient)", L"&c  (constant)"};
    const wchar_t *defaults[] = {L"1", L"-3", L"2"};
    for (int i = 0; i < 3; ++i) {
      control(L"STATIC", labels[i], 0, 44 + 208 * i, 96, 172, 22);
      coefficients_[i] = edit(defaults[i], 44 + 208 * i, 136, 172, 30, aId + i, 20);
    }
    result_ = control(L"EDIT", L"Enter the coefficients, then choose Solve.",
        WS_TABSTOP | ES_READONLY | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL,
        44, 246, 592, 108, resultId);
    useFont(result_, 18);
    status_ = control(L"STATIC", L"", 0, 24, 380, 632, 36, statusId);
    useFont(status_, 12);
    button(L"Clear", 24, 432, 100, 34, clearId);
    copy_ = button(L"Copy results", 136, 432, 136, 34, copyId);
    EnableWindow(copy_, FALSE);
    button(L"Close", 420, 432, 112, 34, IDCANCEL);
    button(L"Solve", 544, 432, 112, 34, IDOK);
    firstFocus_ = coefficients_[0];
    ready_ = true;
    message(L"Use numbers or expressions in the current DEG/RAD mode. Enter solves and Esc closes.");
  }
  void paint(Gdiplus::Graphics &g) override {
    heading(g, L"Quadratic solver", L"a x\u00b2 + b x + c = 0  |  Real or complex roots");
    card(g, 24, 120, 632, 64);
    card(g, 24, 208, 632, 160);
    inkTheme::drawText(g, L"SOLUTIONS", {44, 218, 592, 20}, 11, inkTheme::muted, FW_SEMIBOLD);
  }
  COLORREF textColor(HWND control) const override {
    if (control == status_) return error_ ? inkTheme::danger : inkTheme::muted;
    return control == result_ ? inkTheme::accent : inkTheme::textColor;
  }
  void message(const wchar_t *text, bool error = false) {
    error_ = error; SetWindowTextW(status_, text); InvalidateRect(status_, nullptr, TRUE);
  }
  void invalidateResult() {
    resultText_.clear(); EnableWindow(copy_, FALSE);
    SetWindowTextW(result_, L"Coefficients changed. Choose Solve to update the results.");
  }
  void solve() {
    double values[3]{};
    for (int i = 0; i < 3; ++i) {
      inkMath::Expression expression;
      std::string error;
      bool valid = compileControl(coefficients_[i], expression, error);
      if (valid && expression.usesX()) { valid = false; error = "A coefficient cannot contain x."; }
      const auto evaluated = valid ? expression.evaluate(0, angleMode(), answer())
                                   : inkMath::Evaluation{false, 0, error};
      if (!evaluated.ok) {
        invalidateResult();
        const std::wstring text = std::wstring(1, wchar_t(L'a' + i)) + L": " + wide(evaluated.error);
        message(text.c_str(), true); SetFocus(coefficients_[i]); return;
      }
      values[i] = evaluated.value;
    }
    const auto solved = inkMath::solveQuadratic(values[0], values[1], values[2]);
    if (!solved.ok) { invalidateResult(); message(wide(solved.error).c_str(), true); return; }
    const auto formatted = wide(inkMath::formatEquationResult(solved));
    SetWindowTextW(result_, formatted.c_str());
    resultText_ = L"a = " + wide(inkMath::formatNumber(values[0])) +
        L", b = " + wide(inkMath::formatNumber(values[1])) +
        L", c = " + wide(inkMath::formatNumber(values[2])) + L"\r\n" + formatted;
    EnableWindow(copy_, TRUE);
    message(L"Copy results includes the coefficients and solutions.");
  }
  void copy() {
    if (resultText_.empty()) { message(L"Solve the equation before copying results.", true); return; }
    const SIZE_T bytes = (resultText_.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) { message(L"Could not allocate clipboard memory.", true); return; }
    void *target = GlobalLock(memory);
    if (!target) { GlobalFree(memory); message(L"Could not prepare clipboard data.", true); return; }
    std::memcpy(target, resultText_.c_str(), bytes); GlobalUnlock(memory);
    bool copied = false;
    if (OpenClipboard(window_)) {
      copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
      CloseClipboard();
    }
    if (!copied) GlobalFree(memory);
    message(copied ? L"Coefficients and solutions copied." : L"Clipboard is busy. Try Copy results again.", !copied);
  }
  void command(int id, int notification) override {
    if (!ready_) return;
    if (id >= aId && id <= cId && notification == EN_CHANGE) {
      invalidateResult(); message(L"Press Enter to solve. Coefficients may contain expressions.");
    } else if (id == IDOK) solve();
    else if (id == copyId) copy();
    else if (id == clearId) {
      for (HWND field : coefficients_) SetWindowTextW(field, L"");
      invalidateResult(); SetFocus(coefficients_[0]);
    }
  }
};

class CalculatorDialog final : public Dialog {
public:
  CalculatorDialog(HWND owner, HINSTANCE instance, UINT dpi) : Dialog(owner, instance, dpi) {}
protected:
  enum : int { expressionId = 600, resultId, radId, degId, statusId, copyId, quadraticId, buttonBase = 700 };
  HWND expression_ = nullptr, result_ = nullptr, error_ = nullptr, rad_ = nullptr, deg_ = nullptr;
  std::wstring resultText_;
  bool haveResult_ = false;
  bool statusError_ = false, ready_ = false;
  void build() override {
    expression_ = edit(L"", 44, 132, 672, 30, expressionId, 21);
    SendMessageW(expression_, EM_SETCUEBANNER, TRUE,
                  reinterpret_cast<LPARAM>(L"e.g. sin(pi / 2) + sqrt(9)"));
    result_ = edit(L"0", 128, 188, 588, 40, resultId, 29, ES_READONLY | ES_RIGHT);
    useFont(result_, 29, FW_SEMIBOLD);
    button(L"Copy", 646, 102, 70, 28, copyId);
    button(L"Quadratic...", 440, 24, 142, 34, quadraticId);
    rad_ = button(L"RAD", 596, 24, 64, 34, radId);
    deg_ = button(L"DEG", 664, 24, 64, 34, degId);
    error_ = control(L"STATIC", L"Enter calculates. Esc closes. Your last answer is available as Ans.",
                       0, 24, 252, 712, 34, statusId);
    useFont(error_, 12);
    setMode(rad_, deg_);
    const auto &buttons = calculatorButtons();
    for (std::size_t i = 0; i < buttons.size(); ++i) {
      const bool equal = std::wcscmp(buttons[i].insert, L"EQUAL") == 0;
      const bool scientific = i < 30;
      const int index = static_cast<int>(scientific ? i : i - 30);
      button(buttons[i].label,
              (scientific ? 24 : 432) + (index % (scientific ? 6 : 4)) * (scientific ? 64 : 78),
              316 + (index / (scientific ? 6 : 4)) * 52,
              scientific ? 56 : 70, 44, equal ? IDOK : buttonBase + static_cast<int>(i));
    }
    firstFocus_ = expression_;
    ready_ = true;
  }
  bool selected(int id) const override {
    return (id == radId && angleMode() == inkMath::AngleMode::Radians) ||
           (id == degId && angleMode() == inkMath::AngleMode::Degrees);
  }
  COLORREF textColor(HWND control) const override {
    if (control == error_) return statusError_ ? inkTheme::danger : inkTheme::muted;
    if (control == result_) return statusError_ ? inkTheme::danger : inkTheme::accent;
    return inkTheme::textColor;
  }
  bool arrowKey(WPARAM key) override {
    if ((GetFocus() == rad_ || GetFocus() == deg_) && (key == VK_LEFT || key == VK_RIGHT)) {
      command(key == VK_LEFT ? radId : degId, BN_CLICKED); return true;
    }
    return false;
  }
  void paint(Gdiplus::Graphics &g) override {
    heading(g, L"Calculator", L"Scientific functions, with room to think.");
    inkTheme::roundedRect(g, {590, 18, 144, 46}, RGB(232,240,241), 12, RGB(232,240,241), 0);
    card(g, 24, 90, 712, 154, 18);
    inkTheme::drawText(g, L"EXPRESSION", {44, 104, 280, 20}, 11, inkTheme::muted, FW_SEMIBOLD);
    Gdiplus::Pen divider(inkTheme::color(inkTheme::border), 1);
    g.DrawLine(&divider, 44.f, 176.f, 716.f, 176.f);
    inkTheme::drawText(g, L"RESULT", {44, 192, 80, 24}, 11, inkTheme::muted, FW_SEMIBOLD);
    inkTheme::drawText(g, L"SCIENTIFIC", {24, 290, 376, 20}, 11, inkTheme::muted, FW_SEMIBOLD);
    inkTheme::drawText(g, L"NUMBERS & OPERATORS", {432, 290, 304, 20}, 11, inkTheme::muted, FW_SEMIBOLD);
    inkTheme::drawText(g, L"log10 = base 10    ln = natural log    mod = remainder",
                       {24, 580, 712, 20}, 11, inkTheme::muted);
  }
  void drawButton(DRAWITEMSTRUCT item) override {
    const auto &buttons = calculatorButtons();
    const int index = item.CtlID == IDOK ? static_cast<int>(buttons.size() - 1)
                                       : static_cast<int>(item.CtlID) - buttonBase;
    if (index < 0 || index >= static_cast<int>(buttons.size())) { Dialog::drawButton(item); return; }
    const auto &key = buttons[static_cast<std::size_t>(index)];
    const bool hovered = GetPropW(item.hwndItem, L"BzMath.Hover") != nullptr;
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    COLORREF fill = key.style == KeyStyle::Equals ? inkTheme::accent :
                    key.style == KeyStyle::Operator ? inkTheme::accentSoft :
                    key.style == KeyStyle::Number ? inkTheme::surface :
                    key.style == KeyStyle::Utility ? RGB(228,237,240) : RGB(235,241,243);
    if (hovered) fill = key.style == KeyStyle::Equals ? RGB(0,137,132) :
                        key.style == KeyStyle::Number ? RGB(246,250,251) : RGB(217,234,234);
    if (pressed) fill = key.style == KeyStyle::Equals ? RGB(0,118,114) : RGB(199,224,223);
    const COLORREF ink = key.style == KeyStyle::Equals ? inkTheme::surface :
                         key.style == KeyStyle::Operator ? inkTheme::accent : inkTheme::textColor;
    const float size = key.style == KeyStyle::Equals || key.style == KeyStyle::Operator ? 24.f :
                        key.style == KeyStyle::Number ? 21.f : 13.f;
    const int saved = SaveDC(item.hDC);
    SetMapMode(item.hDC, MM_TEXT); SetWindowOrgEx(item.hDC, 0, 0, nullptr);
    SetViewportOrgEx(item.hDC, 0, 0, nullptr);
    FillRect(item.hDC, &item.rcItem, inkTheme::backgroundBrush());
    {
      Gdiplus::Graphics g(item.hDC);
      g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
      const float s = dpi_ / 96.f;
      Gdiplus::RectF rect(static_cast<float>(item.rcItem.left) + s,
                          static_cast<float>(item.rcItem.top) + s,
                          static_cast<float>(item.rcItem.right - item.rcItem.left) - 2*s,
                          static_cast<float>(item.rcItem.bottom - item.rcItem.top) - 2*s);
      inkTheme::roundedRect(g, rect, fill, 10*s,
                            key.style == KeyStyle::Equals ? fill : inkTheme::border, s);
      if (pressed) rect.Y += s;
      inkTheme::drawText(g, key.label, rect, size*s, ink,
                         key.style == KeyStyle::Equals ? FW_SEMIBOLD : FW_NORMAL,
                         Gdiplus::StringAlignmentCenter);
    }
    if (item.itemState & ODS_FOCUS) {
      RECT focus = item.rcItem; InflateRect(&focus, -scale(6), -scale(6)); DrawFocusRect(item.hDC, &focus);
    }
    RestoreDC(item.hDC, saved);
  }
  void status(const wchar_t *text, bool error = false) {
    statusError_ = error;
    SetWindowTextW(error_, text); InvalidateRect(error_, nullptr, TRUE);
    InvalidateRect(result_, nullptr, FALSE);
  }
  void command(int id, int notification) override {
    if (!ready_) return;
    if (id == expressionId && notification == EN_CHANGE) {
      status(L"Press Enter or = to calculate."); return;
    }
    if (id == IDOK) { evaluate(); return; }
    if (id == copyId) { copy(); return; }
    if (id == quadraticId) {
      QuadraticDialog solver(window_, instance_, dpi_);
      solver.run(L"Quadratic equation solver", 680, 480);
      return;
    }
    if (id == radId || id == degId) {
      angleMode() = id == radId ? inkMath::AngleMode::Radians : inkMath::AngleMode::Degrees;
      setMode(rad_, deg_);
      status(id == radId ? L"Trigonometric angles use radians." : L"Trigonometric angles use degrees.");
      return;
    }
    const int index = id - buttonBase;
    const auto &buttons = calculatorButtons();
    if (index < 0 || index >= static_cast<int>(buttons.size())) return;
    const wchar_t *insert = buttons[static_cast<std::size_t>(index)].insert;
    if (std::wcscmp(insert, L"CLEAR") == 0) {
      SetWindowTextW(expression_, L""); SetWindowTextW(result_, L"0");
      status(L"Cleared. Your previous answer remains in Ans."); haveResult_ = false;
    } else if (std::wcscmp(insert, L"BACK") == 0) {
      DWORD start = 0, end = 0;
      SendMessageW(expression_, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
      if (start == end && start > 0) SendMessageW(expression_, EM_SETSEL, start - 1, end);
      SendMessageW(expression_, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L""));
    } else SendMessageW(expression_, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(insert));
    SetFocus(expression_);
  }
  void evaluate() {
    inkMath::Expression expression;
    std::string error;
    bool compiled = compileControl(expression_, expression, error);
    if (compiled && expression.usesX()) { compiled = false; error = "Use the Graph tool for expressions containing x."; }
    const auto evaluated = compiled ? expression.evaluate(0, angleMode(), answer())
                                    : inkMath::Evaluation{false, 0, error};
    haveResult_ = evaluated.ok;
    if (!evaluated.ok) {
      SetWindowTextW(result_, L"Error");
      status(wide(evaluated.error).c_str(), true); return;
    }
    answer() = evaluated.value;
    resultText_ = wide(inkMath::formatNumber(evaluated.value));
    SetWindowTextW(result_, resultText_.c_str());
    status(angleMode() == inkMath::AngleMode::Degrees ? L"DEG  |  Result stored in Ans." : L"RAD  |  Result stored in Ans.");
  }
  void copy() {
    if (!haveResult_) { status(L"Evaluate an expression before copying its result.", true); return; }
    const SIZE_T size = (resultText_.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!memory) { status(L"Could not allocate clipboard memory.", true); return; }
    void *target = GlobalLock(memory);
    if (!target) { GlobalFree(memory); status(L"Could not prepare the clipboard.", true); return; }
    std::memcpy(target, resultText_.c_str(), size);
    GlobalUnlock(memory);
    bool copied = false;
    if (OpenClipboard(window_)) {
      copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
      CloseClipboard();
    }
    if (!copied) GlobalFree(memory);
    status(copied ? L"Result copied." : L"Clipboard is busy. Try Copy again.", !copied);
  }
};
} // namespace detail

inline bool ShowGraph(HWND owner, HINSTANCE instance, UINT dpi,
                      std::vector<ink::Stroke> &result, unsigned color, float width,
                      ink::LinePattern pattern = ink::LinePattern::Solid) {
  detail::GraphDialog dialog(owner, instance, dpi, color, width, pattern);
  if (!dialog.run(L"Plot a function", 760, 560)) return false;
  result = std::move(dialog.result);
  return true;
}
inline void ShowCalculator(HWND owner, HINSTANCE instance, UINT dpi) {
  detail::CalculatorDialog dialog(owner, instance, dpi);
  dialog.run(L"Scientific calculator", 760, 610);
}
} // namespace mathUI
#endif
