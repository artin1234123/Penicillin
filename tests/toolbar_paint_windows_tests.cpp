#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../paint_buffer.h"
#include "../ui_glyph.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <vector>

#define CHECK(x) do { if (!(x)) { \
  std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; std::exit(1); \
} } while (false)

class Surface {
public:
  HDC dc = CreateCompatibleDC(nullptr);
  int width, height;
  HBITMAP bitmap = nullptr;
  HGDIOBJ previous = nullptr;
  unsigned *pixels = nullptr;
  Surface(int w, int h) : width(w), height(h) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *data = nullptr;
    bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &data, nullptr, 0);
    CHECK(dc && bitmap && data);
    pixels = static_cast<unsigned*>(data);
    previous = SelectObject(dc, bitmap);
    CHECK(previous && previous != HGDI_ERROR);
  }
  ~Surface() {
    SelectObject(dc, previous);
    DeleteObject(bitmap);
    DeleteDC(dc);
  }
  void clear(unsigned rgb) {
    GdiFlush();
    std::fill(pixels, pixels + width*height, rgb);
  }
  unsigned pixel(int x, int y) const {
    GdiFlush();
    return pixels[y*width+x] & 0xFFFFFF;
  }
};

static void fill(HDC dc, RECT r, COLORREF color) {
  HBRUSH brush = CreateSolidBrush(color);
  CHECK(brush && FillRect(dc, &r, brush));
  CHECK(DeleteObject(brush));
}
static void dpiMapping(HDC dc, int dpi) {
  CHECK(SetMapMode(dc, MM_ANISOTROPIC));
  CHECK(SetWindowExtEx(dc, 96, 96, nullptr));
  CHECK(SetViewportExtEx(dc, dpi, dpi, nullptr));
}

static void atomicFrameAtEverySize() {
  for (int dpi : {96, 144, 192}) {
    for (int logicalHeight : {80, 880}) {
      const int width = MulDiv(64, dpi, 96), height = MulDiv(logicalHeight, dpi, 96);
      Surface target(width, height);
      target.clear(0x235789);
      const RECT client{0, 0, width, height};
      dpiMapping(target.dc, dpi);
      const bool buffered = inkPaint::Paint(target.dc, client, client, [&](HDC dc) {
        CHECK(dc != target.dc);
        dpiMapping(dc, dpi);
        fill(dc, {0, 0, 64, logicalHeight}, RGB(247, 250, 251));
        // A reader of the front surface must still see the previous complete
        // frame after the background and after each intermediate toolbar row.
        CHECK(target.pixel(width/2, height/2) == 0x235789);
        const int rows = logicalHeight == 80 ? 1 : 17;
        for (int row = 0; row < rows; ++row) {
          RECT button{9, 44+row*36, 55, 76+row*36};
          fill(dc, button, RGB(211, 243, 235));
          inkUI::DrawGlyph(dc, row == 0 ? 1 : 11, button, true,
                           0xFFFF4665, false, dpi/96.f);
          CHECK(target.pixel(width/2, height-2) == 0x235789);
          CHECK(GetMapMode(dc) == MM_ANISOTROPIC);
        }
        // Bottom pixels catch a truncated/partially rendered tall toolbar.
        fill(dc, {0, logicalHeight-3, 64, logicalHeight}, RGB(13, 145, 127));
      });
      CHECK(buffered);
      CHECK(target.pixel(width/2, height-2) == 0x0D917F);
      CHECK(target.pixel(1, 1) == 0xF7FAFB);
      CHECK(target.pixel(MulDiv(10, dpi, 96), MulDiv(45, dpi, 96)) == 0xD3F3EB);
      CHECK(GetMapMode(target.dc) == MM_ANISOTROPIC);
      SIZE window{}, viewport{};
      CHECK(GetWindowExtEx(target.dc, &window) && GetViewportExtEx(target.dc, &viewport));
      CHECK(window.cx == 96 && window.cy == 96 && viewport.cx == dpi && viewport.cy == dpi);
    }
  }
}

static void dirtyClipAndMappings() {
  Surface target(160, 160);
  target.clear(0xFFFFFF);
  // A disjoint device clip must survive map normalization for presentation.
  HRGN first = CreateRectRgn(10, 10, 40, 40), second = CreateRectRgn(70, 70, 110, 110);
  CHECK(first && second && CombineRgn(first, first, second, RGN_OR) != ERROR);
  CHECK(SelectClipRgn(target.dc, first) != ERROR);
  DeleteObject(first); DeleteObject(second);
  dpiMapping(target.dc, 144);
  CHECK(SetWindowOrgEx(target.dc, 3, 4, nullptr));
  CHECK(SetViewportOrgEx(target.dc, 8, 9, nullptr));
  inkPaint::Buffer buffer(target.dc, 160, 160);
  CHECK(buffer);
  fill(buffer.dc(), {0, 0, 160, 160}, RGB(20, 40, 60));
  dpiMapping(buffer.dc(), 192);
  CHECK(SetWindowOrgEx(buffer.dc(), 5, 6, nullptr));
  CHECK(SetViewportOrgEx(buffer.dc(), 10, 11, nullptr));
  CHECK(buffer.present({0, 0, 90, 90}));
  CHECK(target.pixel(20, 20) == 0x14283C);
  CHECK(target.pixel(80, 80) == 0x14283C);
  CHECK(target.pixel(50, 50) == 0xFFFFFF); // Between the clipped islands.
  CHECK(target.pixel(100, 100) == 0xFFFFFF); // Outside the dirty rectangle.
  POINT window{}, viewport{};
  CHECK(GetWindowOrgEx(target.dc, &window) && GetViewportOrgEx(target.dc, &viewport));
  CHECK(window.x == 3 && window.y == 4 && viewport.x == 8 && viewport.y == 9);
  CHECK(GetWindowOrgEx(buffer.dc(), &window) && GetViewportOrgEx(buffer.dc(), &viewport));
  CHECK(window.x == 5 && window.y == 6 && viewport.x == 10 && viewport.y == 11);
  CHECK(GetMapMode(buffer.dc()) == MM_ANISOTROPIC);
  CHECK(buffer.present({170, 170, 180, 180})); // Empty intersections are harmless.
}

static void fractionalResizeCoverage() {
  for (int dpi : {113, 125, 144, 175, 192}) {
    Surface target(101, 173);
    target.clear(0xFF00FF);
    const RECT client{0, 0, 101, 173};
    CHECK(inkPaint::Paint(target.dc, client, client, [&](HDC dc) {
      dpiMapping(dc, dpi);
      fill(dc, {0, 0, (client.right*96+dpi-1)/dpi,
                      (client.bottom*96+dpi-1)/dpi}, RGB(247, 250, 251));
    }));
    for (int y = 0; y < target.height; ++y)
      for (int x = 0; x < target.width; ++x)
        CHECK(target.pixel(x, y) == 0xF7FAFB);
  }
}

static HBITMAP WINAPI allocationFailure(HDC, int, int) { return nullptr; }
static void fallbackAndResources() {
  Surface target(192, 192);
  target.clear(0xFFFFFF);
  dpiMapping(target.dc, 144);
  int calls = 0;
  CHECK(!inkPaint::Paint(target.dc, {0, 0, 192, 192}, {0, 0, 192, 192}, [&](HDC dc) {
    ++calls;
    CHECK(dc == target.dc && GetMapMode(dc) == MM_TEXT);
    fill(dc, {0, 0, 192, 192}, RGB(1, 2, 3));
  }, allocationFailure));
  CHECK(calls == 1 && target.pixel(180, 180) == 0x010203);
  CHECK(GetMapMode(target.dc) == MM_ANISOTROPIC);
  const DWORD resources = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
  CHECK(resources > 0);
  for (int i = 0; i < 300; ++i) {
    const int width = 32 + i%100, height = 24 + i%150;
    const RECT client{0, 0, width, height};
    CHECK(inkPaint::Paint(target.dc, client, client, [&](HDC dc) {
      fill(dc, client, RGB(90, 100, 110));
    }));
    inkPaint::Buffer failed(target.dc, width, height, allocationFailure);
    CHECK(!failed && failed.dc() == nullptr && !failed.present(client));
  }
  GdiFlush();
  CHECK(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) == resources);
  inkPaint::Buffer empty(target.dc, 0, 0);
  CHECK(!empty);
}

int main() {
  Gdiplus::GdiplusStartupInput input;
  ULONG_PTR token = 0;
  CHECK(Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok);
  atomicFrameAtEverySize();
  dirtyClipAndMappings();
  fractionalResizeCoverage();
  fallbackAndResources();
  Gdiplus::GdiplusShutdown(token);
  std::cout << "Toolbar buffered painting tests passed\n";
}
