// Windows-only cursor ownership/metadata regression test.
// Compile-tested on Linux via MinGW; execute on Windows to validate resources.
#define UNICODE
#define _UNICODE
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <gdiplus.h>
#include <cstdlib>
#include <iostream>

// Synthetic DPI inputs exercise actual native cursor creation at each scale.
// No claim is made that this simulates per-monitor window transitions.
static unsigned testDpi = 96;
static UINT TestDpiForWindow(HWND) { return testDpi; }
static UINT TestDpiForSystem() { return 96; }
#define GetDpiForWindow TestDpiForWindow
#define GetDpiForSystem TestDpiForSystem
#include "../cursors_win.h"
#undef GetDpiForWindow
#undef GetDpiForSystem

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << "FAIL " << __LINE__ << ": " #x "\n";                        \
      std::exit(1);                                                            \
    }                                                                          \
  } while (false)

static void inspect(HCURSOR cursor, unsigned dpi) {
  CHECK(cursor != nullptr);
  ICONINFO info{};
  CHECK(GetIconInfo(cursor, &info));
  const auto m = inkCursor::metrics(dpi);
  const bool metadata = !info.fIcon &&
                        info.xHotspot == static_cast<DWORD>(m.hotX) &&
                        info.yHotspot == static_cast<DWORD>(m.hotY);
  BITMAP color{}, mask{};
  const bool bitmaps = GetObjectW(info.hbmColor, sizeof(color), &color) &&
                       GetObjectW(info.hbmMask, sizeof(mask), &mask);
  if (info.hbmColor)
    DeleteObject(info.hbmColor);
  if (info.hbmMask)
    DeleteObject(info.hbmMask);
  CHECK(metadata);
  CHECK(bitmaps);
  CHECK(color.bmWidth == m.size && color.bmHeight == m.size);
  CHECK(color.bmBitsPixel == 32);
  CHECK(mask.bmWidth == m.size && mask.bmHeight == m.size);
  CHECK(mask.bmBitsPixel == 1);
}
int main() {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  Gdiplus::GdiplusStartupInput input;
  ULONG_PTR token = 0;
  CHECK(Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok);
  const auto arrow = LoadCursorW(nullptr, IDC_ARROW);
  CHECK(arrow);
  const ink::Tool tools[] = {ink::Tool::Pencil, ink::Tool::Eraser,
                             ink::Tool::Line,   ink::Tool::Circle,
                             ink::Tool::Square, ink::Tool::Rectangle};
  {
    inkCursor::Cache cache;
    CHECK(cache.get(ink::Tool::Mouse, nullptr, 0xff112233) == arrow);
    CHECK(cache.get(static_cast<ink::Tool>(999), nullptr, 0xff112233) == arrow);
    for (unsigned dpi : {96u, 144u, 192u, 384u}) {
      testDpi = dpi;
      for (auto tool : tools)
        inspect(cache.get(tool, nullptr, 0xff112233), dpi);
    }
    // Warm all native code paths before collecting per-process resource counts.
    cache.clear();
    SetLastError(0);
    const DWORD gdiBefore = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    const DWORD userBefore =
        GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    CHECK(gdiBefore != 0 || GetLastError() == 0);
    for (unsigned cycle = 0; cycle < 100; ++cycle) {
      testDpi = 96 + (cycle % 4) * 96;
      const unsigned color = 0xff000000u | (cycle * 3571u);
      for (auto tool : tools) {
        auto cursor = cache.get(tool, nullptr, color);
        inspect(cursor, testDpi);
        CHECK(cache.get(tool, nullptr, color) == cursor);
        SetCursor(cursor);
      }
      cache.clear();
      CHECK(GetCursor() == arrow);
    }
    const DWORD gdiAfter = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    const DWORD userAfter =
        GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    CHECK(gdiAfter <= gdiBefore);
    CHECK(userAfter <= userBefore);
    // Destruction also handles a live, selected custom cursor.
    SetCursor(cache.get(ink::Tool::Pencil, nullptr, 0xffabcdef));
  }
  CHECK(GetCursor() == arrow);
  Gdiplus::GdiplusShutdown(token);
  std::cout << "Native cursor metadata and resource regression tests passed.\n";
}
