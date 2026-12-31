// Real Win32 controls and callbacks, kept hidden throughout. These tests never
// inject input, open a modal loop, or read/write the system clipboard.
#include "../math_win.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {
void expect(bool value, const char *message) {
  if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}

void click(HWND window, int id) {
  HWND child = GetDlgItem(window, id);
  expect(child != nullptr, "command control exists");
  SendMessageW(window, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<LPARAM>(child));
}

void set(HWND window, int id, const wchar_t *value) {
  expect(SetWindowTextW(GetDlgItem(window, id), value) != FALSE, "native edit accepts text");
}

std::wstring value(HWND window, int id) {
  return mathUI::detail::textOf(GetDlgItem(window, id));
}

void hiddenAndContained(HWND window) {
  expect(IsWindow(window) && !IsWindowVisible(window), "dialog remains hidden");
  RECT client{}; GetClientRect(window, &client);
  int count = 0;
  for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
    ++count;
    RECT rect{}; GetWindowRect(child, &rect);
    MapWindowPoints(nullptr, window, reinterpret_cast<POINT *>(&rect), 2);
    expect(rect.left >= 0 && rect.top >= 0 && rect.right <= client.right && rect.bottom <= client.bottom,
           "every native control fits inside the client area");
    expect(rect.right > rect.left && rect.bottom > rect.top, "controls have nonzero extents");
    wchar_t kind[16]{}; GetClassNameW(child, kind, 16);
    if (std::wcscmp(kind, L"Button") == 0 || std::wcscmp(kind, L"Edit") == 0)
      expect((GetWindowLongPtrW(child, GWL_STYLE) & WS_TABSTOP) != 0, "interactive controls are in Tab order");
  }
  expect(count >= 10, "dialog built its expected native controls");
}

void drawButtons(HWND window) {
  HDC screen = GetDC(nullptr);
  HDC memory = CreateCompatibleDC(screen);
  HBITMAP bitmap = CreateCompatibleBitmap(screen, 512, 128);
  expect(memory && bitmap, "offscreen button target exists");
  HGDIOBJ old = SelectObject(memory, bitmap);
  for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
    wchar_t kind[16]{}; GetClassNameW(child, kind, 16);
    if (std::wcscmp(kind, L"Button") != 0) continue;
    DRAWITEMSTRUCT draw{};
    draw.CtlType = ODT_BUTTON; draw.CtlID = static_cast<UINT>(GetDlgCtrlID(child));
    draw.itemAction = ODA_DRAWENTIRE; draw.hwndItem = child; draw.hDC = memory;
    GetClientRect(child, &draw.rcItem);
    for (UINT state : {0u, static_cast<UINT>(ODS_FOCUS), static_cast<UINT>(ODS_SELECTED),
                       static_cast<UINT>(ODS_DISABLED | ODS_FOCUS)}) {
      draw.itemState = state;
      expect(SendMessageW(window, WM_DRAWITEM, draw.CtlID, reinterpret_cast<LPARAM>(&draw)) == TRUE,
             "owner-draw callback handles every button and state");
    }
    SendMessageW(child, WM_MOUSEMOVE, 0, 0);
    expect(GetPropW(child, L"BzMath.Hover") != nullptr, "hover state tracks native button motion");
    SendMessageW(window, WM_DRAWITEM, draw.CtlID, reinterpret_cast<LPARAM>(&draw));
    SendMessageW(child, WM_MOUSELEAVE, 0, 0);
    expect(!GetPropW(child, L"BzMath.Hover"), "hover state clears on leave");
  }
  SelectObject(memory, old); DeleteObject(bitmap); DeleteDC(memory); ReleaseDC(nullptr, screen);
}

void calculator(HWND owner, HINSTANCE instance) {
  mathUI::detail::answer() = 0;
  mathUI::detail::angleMode() = inkMath::AngleMode::Radians;
  mathUI::detail::CalculatorDialog dialog(owner, instance, 96);
  HWND window = dialog.createWindow(L"Hidden calculator test", 760, 610);
  expect(window != nullptr, "calculator constructs");
  hiddenAndContained(window); drawButtons(window);
  expect(mathUI::detail::calculatorButtons().size() == 50, "complete grouped keypad is present");
  expect(value(window, 606).find(L"Quadratic") != std::wstring::npos,
         "quadratic solver is directly accessible from the calculator");
  click(window, 605); // Invalid Copy path deliberately avoids touching clipboard.
  expect(value(window, 604).find(L"before copying") != std::wstring::npos, "Copy requires a successful result");
  set(window, 600, L"sin(30)"); click(window, 603); click(window, IDOK);
  expect(value(window, 601) == L"0.5", "DEG selection changes scientific evaluation");
  set(window, 600, L"sin(pi/2)"); click(window, 602);
  MSG enter{}; enter.hwnd = GetDlgItem(window, 600); enter.message = WM_KEYDOWN; enter.wParam = VK_RETURN;
  expect(dialog.routeKey(enter) && value(window, 601) == L"1", "Enter calculates in radians");
  set(window, 600, L"Ans*2"); click(window, IDOK);
  expect(value(window, 601) == L"2" && mathUI::detail::answer() == 2, "Ans uses the previous successful answer");
  set(window, 600, L"sqrt(-1)"); click(window, IDOK);
  expect(value(window, 601) == L"Error" && mathUI::detail::answer() == 2, "domain errors preserve Ans");
  expect(!value(window, 604).empty(), "domain error is explained inline");
  click(window, 730);
  expect(value(window, 600).empty() && value(window, 601) == L"0", "AC clears display and expression");
  expect(mathUI::detail::answer() == 2, "AC preserves previous answer");
  set(window, 600, L"1234");
  SendMessageW(GetDlgItem(window, 600), EM_SETSEL, 1, 3); click(window, 731);
  expect(value(window, 600) == L"14", "Backspace removes a selected range");
  SendMessageW(GetDlgItem(window, 600), EM_SETSEL, 2, 2); click(window, 731);
  expect(value(window, 600) == L"1", "Backspace removes the preceding character");
  SendMessageW(GetDlgItem(window, 600), EM_SETSEL, 0, 0); click(window, 731);
  expect(value(window, 600) == L"1", "Backspace at the beginning is safe");
  const auto &keys = mathUI::detail::calculatorButtons();
  for (std::size_t i = 0; i < keys.size(); ++i) {
    const std::wstring insert = keys[i].insert;
    if (insert == L"CLEAR" || insert == L"BACK" || insert == L"EQUAL") continue;
    set(window, 600, L"old");
    SendMessageW(GetDlgItem(window, 600), EM_SETSEL, 0, -1);
    click(window, 700 + static_cast<int>(i));
    expect(value(window, 600) == insert, "each keypad action inserts its exact parser token");
  }
  set(window, 600, L"\u06F2\u00D7\u06F3 + \u0664"); click(window, IDOK);
  expect(value(window, 601) == L"10", "native editor supports Persian digits and math symbols");
  set(window, 600, L"x+1"); click(window, IDOK);
  expect(value(window, 604).find(L"Graph") != std::wstring::npos, "calculator directs variable expressions to Graph");
  MSG unrelated = enter; unrelated.hwnd = owner;
  expect(!dialog.routeKey(unrelated), "dialog ignores keyboard messages from other windows");
  hiddenAndContained(window);
  enter.wParam = VK_ESCAPE;
  expect(dialog.routeKey(enter) && !IsWindow(window), "Escape closes calculator");
}

void solver(HWND owner, HINSTANCE instance) {
  mathUI::detail::angleMode() = inkMath::AngleMode::Degrees;
  mathUI::detail::answer() = 4;
  mathUI::detail::QuadraticDialog dialog(owner, instance, 96);
  HWND window = dialog.createWindow(L"Hidden quadratic solver", 680, 480);
  expect(window != nullptr, "solver constructs");
  hiddenAndContained(window); drawButtons(window);
  expect(!IsWindowEnabled(GetDlgItem(window, 805)), "no stale solution can be copied");
  set(window, 800, L"\u06F1");
  set(window, 801, L"\u2212\u06F3");
  set(window, 802, L"sqrt(Ans)");
  MSG enter{};
  enter.hwnd = GetDlgItem(window, 802); enter.message = WM_KEYDOWN; enter.wParam = VK_RETURN;
  expect(dialog.routeKey(enter) && value(window, 803).find(L"x1 = 1\r\nx2 = 2") != std::wstring::npos,
         "Enter solves expressions with Persian digits and Ans");
  expect(IsWindowEnabled(GetDlgItem(window, 805)) &&
         dialog.copyText().find(L"a = 1, b = -3, c = 2") != std::wstring::npos &&
         dialog.copyText().find(value(window, 803)) != std::wstring::npos,
         "copy payload contains equation and solutions");
  set(window, 801, L"0");
  expect(!IsWindowEnabled(GetDlgItem(window, 805)) && dialog.copyText().empty(),
         "editing a coefficient invalidates the result");
  set(window, 802, L"sin(90)"); click(window, IDOK);
  expect(value(window, 803).find(L"0 + 1 i") != std::wstring::npos &&
         value(window, 803).find(L"0 - 1 i") != std::wstring::npos,
         "complex results honor calculator angle mode");
  set(window, 800, L"x+1"); click(window, IDOK);
  expect(value(window, 804).find(L"cannot contain x") != std::wstring::npos &&
         !IsWindowEnabled(GetDlgItem(window, 805)), "variable coefficient shows an inline error");
  set(window, 800, L"1/0"); click(window, IDOK);
  expect(value(window, 804).find(L"a:") == 0 && dialog.copyText().empty(), "invalid coefficient identifies field");
  set(window, 800, L"0"); click(window, IDOK);
  expect(value(window, 803).find(L"No solution") != std::wstring::npos, "nonzero constant produces no solution");
  set(window, 802, L"0"); click(window, IDOK);
  expect(value(window, 803).find(L"Infinitely") != std::wstring::npos, "zero identity explained");
  click(window, 806);
  expect(value(window, 800).empty() && value(window, 801).empty() && value(window, 802).empty() &&
         dialog.copyText().empty() && mathUI::detail::answer() == 4, "clear removes coefficients and preserves Ans");
  enter.wParam = VK_ESCAPE;
  expect(dialog.routeKey(enter) && !IsWindow(window), "Escape closes solver");
}

void styledGraphs(HWND owner, HINSTANCE instance) {
  for (auto pattern : {ink::LinePattern::Solid, ink::LinePattern::Dash, ink::LinePattern::Dot,
                       ink::LinePattern::DashDot, ink::LinePattern::LongDash,
                       ink::LinePattern::DashDotDot, ink::LinePattern::Wave}) {
    mathUI::detail::GraphDialog dialog(owner, instance, 96, 0x7FC0D0E0, 25, pattern);
    HWND window = dialog.createWindow(L"Hidden styled graph", 760, 560);
    expect(window != nullptr, "styled graph constructs");
    set(window, 400, L"1/x");
    SendMessageW(window, WM_TIMER, 1, 0);
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP buffer = CreateBitmap(760, 560, 1, 32, nullptr);
    expect(dc && buffer, "preview has an offscreen render target");
    auto old = SelectObject(dc, buffer);
    SendMessageW(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
    SelectObject(dc, old); DeleteObject(buffer); DeleteDC(dc);
    click(window, IDOK);
    int pieces = 0, axes = 0;
    for (const auto &stroke : dialog.result) {
      if (stroke.tool == ink::Tool::Polyline) {
        ++pieces;
        expect(stroke.style.pattern == pattern && stroke.width == 25 && stroke.color == 0x7FC0D0E0,
               "every disconnected graph piece keeps width, alpha, color and pattern");
      } else {
        ++axes;
        expect(stroke.tool == ink::Tool::Line && ink::hasDefaultStyle(stroke) && stroke.width == 1.5f,
               "axes stay thin and solid");
      }
    }
    expect(pieces >= 2 && axes == 6, "axes and both sides of the discontinuity are present");
  }
}

void graph(HWND owner, HINSTANCE instance) {
  mathUI::detail::GraphDialog dialog(owner, instance, 96, 0xFF2368AA, 5);
  HWND window = dialog.createWindow(L"Hidden graph test", 760, 560);
  expect(window != nullptr, "graph dialog constructs");
  hiddenAndContained(window); drawButtons(window);
  expect(!IsWindowEnabled(GetDlgItem(window, 403)) && !IsWindowEnabled(GetDlgItem(window, 404)),
         "automatic Y disables manual limits");
  expect(value(window, 409).find(L"selected") != std::wstring::npos, "default parabola has a valid preview");
  click(window, 405);
  expect(IsWindowEnabled(GetDlgItem(window, 403)) && IsWindowEnabled(GetDlgItem(window, 404)),
         "manual Y enables editable limits");
  set(window, 401, L"5"); set(window, 402, L"5"); click(window, IDOK);
  expect(IsWindow(window) && dialog.result.empty(), "invalid bounds keep the graph editor open");
  expect(value(window, 409).find(L"selected") == std::wstring::npos, "invalid range replaces success with error");
  set(window, 401, L"-5"); set(window, 402, L"5");
  set(window, 403, L"-2"); set(window, 404, L"2");
  set(window, 400, L"sin(x)"); click(window, 408);
  expect(mathUI::detail::angleMode() == inkMath::AngleMode::Degrees, "graph DEG segment changes angle mode");
  click(window, 407); click(window, 406);
  SendMessageW(window, WM_TIMER, 1, 0);
  expect(value(window, 409).find(L"selected") != std::wstring::npos, "editing inputs refreshes preview through timer");
  click(window, IDOK);
  expect(!IsWindow(window) && !dialog.result.empty(), "valid graph accepts and returns strokes");
  for (const auto &stroke : dialog.result) {
    expect(stroke.tool == static_cast<ink::Tool>(15) && stroke.color == 0xFF2368AA && stroke.width == 5,
           "axes-off graph consists of styled polylines");
    expect(stroke.points.size() >= 2, "returned paths contain drawable points");
    for (const auto &point : stroke.points)
      expect(std::isfinite(point.x) && std::isfinite(point.y) && point.x >= 0 && point.y >= 0 &&
             point.x <= GetSystemMetrics(SM_CXSCREEN) && point.y <= GetSystemMetrics(SM_CYSCREEN),
             "graph coordinates fit the canvas");
  }
}

void layout(HWND owner, HINSTANCE instance) {
  for (UINT dpi : {96u, 144u, 192u, 288u}) {
    mathUI::detail::CalculatorDialog calc(owner, instance, dpi);
    HWND calcWindow = calc.createWindow(L"Hidden calculator layout test", 760, 610);
    expect(calcWindow != nullptr, "calculator creates at requested DPI");
    hiddenAndContained(calcWindow); DestroyWindow(calcWindow);
    mathUI::detail::QuadraticDialog quadratic(owner, instance, dpi);
    HWND quadraticWindow = quadratic.createWindow(L"Hidden solver layout test", 680, 480);
    expect(quadraticWindow != nullptr, "quadratic solver creates at requested DPI");
    hiddenAndContained(quadraticWindow); DestroyWindow(quadraticWindow);
    mathUI::detail::GraphDialog graphDialog(owner, instance, dpi, 0xFF000000, 2);
    HWND graphWindow = graphDialog.createWindow(L"Hidden graph layout test", 760, 560);
    expect(graphWindow != nullptr, "graph creates at requested DPI");
    hiddenAndContained(graphWindow); DestroyWindow(graphWindow);
  }
  for (const RECT work : {RECT{0,0,640,480}, RECT{0,0,1280,720}, RECT{-1280,0,0,1024}}) {
    for (UINT requested : {96u, 192u, 288u}) {
      const UINT dpi = mathUI::detail::Dialog::fittedDpi(requested, 760, 610, work);
      expect(dpi <= requested && dpi >= 48, "fitted dialog scale is bounded");
      expect(MulDiv(790, dpi, 96) <= work.right - work.left + 1 &&
             MulDiv(675, dpi, 96) <= work.bottom - work.top + 1,
             "small-screen fitting reserves room for the window frame");
    }
  }
}
} // namespace

int main() {
  Gdiplus::GdiplusStartupInput startup; ULONG_PTR gdiplus = 0;
  expect(Gdiplus::GdiplusStartup(&gdiplus, &startup, nullptr) == Gdiplus::Ok, "GDI+ initializes");
  INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_WIN95_CLASSES};
  expect(InitCommonControlsEx(&controls) != FALSE, "native button subclasses initialize");
  HINSTANCE instance = GetModuleHandleW(nullptr);
  HWND owner = CreateWindowExW(0, L"STATIC", L"Hidden math UI test owner", 0,
                               0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
  expect(owner != nullptr, "message-only owner constructs");
  calculator(owner, instance); solver(owner, instance); graph(owner, instance);
  styledGraphs(owner, instance); layout(owner, instance);
  expect(!IsWindowVisible(owner), "test owner was never displayed");
  DestroyWindow(owner);
  UnregisterClassW(L"Penicillin.MathDialog.v15", instance);
  Gdiplus::GdiplusShutdown(gdiplus);
  std::cout << "Native math UI behavior, rendering and layout tests passed.\n";
}
