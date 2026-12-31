#include "../ink_render.h"
#include <cstdlib>
#include <iostream>
#ifdef _WIN32
#include "../ui_glyph.h"
#endif

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << "FAIL " << __LINE__ << ": " #x "\n";                       \
      std::exit(1);                                                            \
    }                                                                          \
  } while (false)

static bool almostEqual(float a, float b) { return std::abs(a - b) < 0.0001f; }
static ink::Point evaluate(inkRender::CubicSpan span, float t) {
  const float u = 1 - t;
  return {u * u * u * span.start.x + 3 * u * u * t * span.control1.x +
              3 * u * t * t * span.control2.x + t * t * t * span.end.x,
          u * u * u * span.start.y + 3 * u * u * t * span.control1.y +
              3 * u * t * t * span.control2.y + t * t * t * span.end.y};
}
static void geometry() {
  const std::vector<ink::Point> points =
      {{0.25f, 0.5f}, {20.25f, 0.5f}, {20.25f, 20.5f}, {5.25f, 5.5f}};
  ink::Point previous = points.front();
  std::size_t spans = 0;
  CHECK(ink::forEachSmoothSpan(points, [&](ink::CurveSpan quadratic) {
    const auto cubic = inkRender::toCubic(quadratic);
    CHECK(almostEqual(cubic.start.x, previous.x) && almostEqual(cubic.start.y, previous.y));
    for (int i = 0; i <= 32; ++i) {
      const float t = float(i) / 32, u = 1 - t;
      const auto p = evaluate(cubic, t);
      CHECK(almostEqual(p.x, u * u * quadratic.start.x +
                          2 * u * t * quadratic.control.x + t * t * quadratic.end.x));
      CHECK(almostEqual(p.y, u * u * quadratic.start.y +
                          2 * u * t * quadratic.control.y + t * t * quadratic.end.y));
      CHECK(p.x >= 0.249f && p.x <= 20.251f);
      CHECK(p.y >= 0.499f && p.y <= 20.501f);
    }
    previous = cubic.end;
    ++spans;
    return true;
  }));
  CHECK(spans == points.size());
  CHECK(almostEqual(previous.x, points.back().x) && almostEqual(previous.y, points.back().y));
  CHECK(!ink::forEachSmoothSpan(points, [](ink::CurveSpan) { return false; }));
  spans = 0;
  CHECK(ink::forEachSmoothSpan({{1, 1}}, [&](ink::CurveSpan) {
    ++spans;
    return true;
  }));
  CHECK(spans == 0);
}

#ifdef _WIN32
static void pressureRaster() {
  using namespace Gdiplus;
  GdiplusStartupInput input;
  ULONG_PTR gdip = 0;
  CHECK(GdiplusStartup(&gdip, &input, nullptr) == Ok);
  {
    Bitmap bitmap(256, 128, PixelFormat32bppARGB);
    {
      Graphics g(&bitmap);
      g.Clear(Color(0, 0, 0, 0));
      inkRender::DrawStroke(g, {ink::Tool::Pencil, 0x70ff4060U, 30,
                                 {{20, 40, .15f}, {128, 40, .5f}, {230, 40, 1.f}}});
      CHECK(g.GetLastStatus() == Ok);
    }
    auto column = [&](int x) {
      int count = 0;
      for (int y = 0; y < 128; ++y) {
        Color p; bitmap.GetPixel(x, y, &p);
        count += p.GetAlpha() > 50;
      }
      return count;
    };
    CHECK(column(210) > column(40) * 2);
    CHECK(column(40) >= 3);
    for (int x = 25; x < 225; ++x) {
      Color p; bitmap.GetPixel(x, 40, &p);
      CHECK(p.GetAlpha() >= 108 && p.GetAlpha() <= 114);
    }
    for (const bool variable : {false, true}) {
      {
        Graphics g(&bitmap);
        g.Clear(Color(0, 0, 0, 0));
        inkRender::DrawStroke(g, {ink::Tool::Pencil, 0x70ff4060U, 20,
          {{20, 20, variable ? .2f : 1.f}, {108, 108, 1.f},
           {20, 108, variable ? .4f : 1.f}, {108, 20, variable ? .7f : 1.f},
           {20, 20, variable ? .2f : 1.f}}});
      }
      unsigned maximum = 0, painted = 0;
      for (int y = 0; y < 128; ++y)
        for (int x = 0; x < 128; ++x) {
          Color p; bitmap.GetPixel(x, y, &p);
          maximum = std::max(maximum, unsigned(p.GetAlpha()));
          painted += p.GetAlpha() > 0;
        }
      CHECK(maximum >= 108 && maximum <= 114);
      CHECK(painted > 500);
    }
    {
      Graphics g(&bitmap);
      g.Clear(Color(0, 0, 0, 0));
      inkRender::DrawStroke(g, {ink::Tool::Polyline, 0xffffffffU, 3,
                                 {{20, 20}, {100, 20}, {100, 100}}});
    }
    Color sharpCorner;
    bitmap.GetPixel(100, 20, &sharpCorner);
    CHECK(sharpCorner.GetAlpha() > 150);
  }
  GdiplusShutdown(gdip);
}
static void glyphPlacement() {
  using namespace Gdiplus;
  GdiplusStartupInput input;
  ULONG_PTR gdip = 0;
  CHECK(GdiplusStartup(&gdip, &input, nullptr) == Ok);
  constexpr int side = 256;
  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth = side;
  info.bmiHeader.biHeight = -side;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  HDC dc = CreateCompatibleDC(nullptr);
  void *pixels = nullptr;
  HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
  CHECK(dc && bitmap && pixels);
  const HGDIOBJ previous = SelectObject(dc, bitmap);
  CHECK(previous && previous != HGDI_ERROR);
  const RECT button{60, 50, 100, 90};
  for (const int dpi : {144, 192}) {
    const float scale = dpi / 96.f;
    for (const int id : {0, 1, 11, 2, 32, 13, 4, 5, 26, 30, 28}) {
      SetMapMode(dc, MM_TEXT);
      SetWindowOrgEx(dc, 0, 0, nullptr);
      SetViewportOrgEx(dc, 0, 0, nullptr);
      CHECK(PatBlt(dc, 0, 0, side, side, WHITENESS));
      SetMapMode(dc, MM_ANISOTROPIC);
      SetWindowExtEx(dc, 96, 96, nullptr);
      SetViewportExtEx(dc, dpi, dpi, nullptr);
      // Include nonzero origins: glyphs follow their explicit RECT, while the
      // caller's map is restored exactly for subsequent GDI button painting.
      SetWindowOrgEx(dc, 3, 4, nullptr);
      SetViewportOrgEx(dc, 7, 9, nullptr);
      inkUI::DrawGlyph(dc, id, button, false, 0xffe84976U, false, scale);
      CHECK(GetMapMode(dc) == MM_ANISOTROPIC);
      SIZE window{}, viewport{};
      POINT windowOrigin{}, viewportOrigin{};
      CHECK(GetWindowExtEx(dc, &window));
      CHECK(GetViewportExtEx(dc, &viewport));
      CHECK(GetWindowOrgEx(dc, &windowOrigin));
      CHECK(GetViewportOrgEx(dc, &viewportOrigin));
      CHECK(window.cx == 96 && window.cy == 96);
      CHECK(viewport.cx == dpi && viewport.cy == dpi);
      CHECK(windowOrigin.x == 3 && windowOrigin.y == 4);
      CHECK(viewportOrigin.x == 7 && viewportOrigin.y == 9);
      GdiFlush();
      const auto *data = static_cast<const unsigned *>(pixels);
      unsigned painted = 0;
      for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
          if ((data[y * side + x] & 0x00ffffffU) != 0x00ffffffU) {
            ++painted;
            CHECK(x >= button.left * scale && x < button.right * scale);
            CHECK(y >= button.top * scale && y < button.bottom * scale);
          }
      CHECK(painted > 30);
    }
  }
  SelectObject(dc, previous);
  DeleteObject(bitmap);
  DeleteDC(dc);
  GdiplusShutdown(gdip);
}
static void raster() {
  using namespace Gdiplus;
  GdiplusStartupInput input;
  ULONG_PTR gdip = 0;
  CHECK(GdiplusStartup(&gdip, &input, nullptr) == Ok);
  {
    Bitmap bitmap(128, 128, PixelFormat32bppARGB);
    CHECK(bitmap.GetLastStatus() == Ok);
    const ink::Stroke highlight{
        ink::Tool::Highlighter, 0x50ffff00U, 18,
        {{20, 20}, {108, 108}, {20, 108}, {108, 20}, {20, 20}}};
    {
      Graphics graphics(&bitmap);
      graphics.Clear(Color(0, 0, 0, 0));
      inkRender::DrawStroke(graphics, highlight);
      CHECK(graphics.GetLastStatus() == Ok);
    }
    unsigned maximum = 0, painted = 0, antialiased = 0;
    for (int y = 0; y < 128; ++y)
      for (int x = 0; x < 128; ++x) {
        Color pixel;
        CHECK(bitmap.GetPixel(x, y, &pixel) == Ok);
        maximum = std::max(maximum, unsigned(pixel.GetAlpha()));
        painted += pixel.GetAlpha() != 0;
        antialiased += pixel.GetAlpha() > 0 && pixel.GetAlpha() < 78;
      }
    CHECK(painted > 500);
    CHECK(maximum >= 78 && maximum <= 82);
    CHECK(antialiased > 20);
    {
      Graphics graphics(&bitmap);
      inkRender::DrawStroke(graphics, highlight);
    }
    maximum = 0;
    for (int y = 0; y < 128; ++y)
      for (int x = 0; x < 128; ++x) {
        Color pixel;
        bitmap.GetPixel(x, y, &pixel);
        maximum = std::max(maximum, unsigned(pixel.GetAlpha()));
      }
    CHECK(maximum > 100 && maximum < 160);
    {
      Graphics graphics(&bitmap);
      graphics.Clear(Color(0, 0, 0, 0));
      inkRender::DrawStroke(graphics,
                            {ink::Tool::Arrow, 0xff00ffffU, 4, {{20, 64}, {100, 64}}});
      inkRender::DrawStroke(graphics,
                            {ink::Tool::Pencil, 0xffffffffU, 4, {{10.5f, 10.5f}}});
      inkRender::DrawStroke(graphics,
                            {ink::Tool::Laser, 0xffff0000U, 3, {{10, 110}, {100, 110}}});
      CHECK(graphics.GetLastStatus() == Ok);
    }
    Color dot, shaft, wing, laser;
    bitmap.GetPixel(10, 10, &dot);
    bitmap.GetPixel(50, 64, &shaft);
    bitmap.GetPixel(88, 70, &wing);
    bitmap.GetPixel(50, 110, &laser);
    CHECK(dot.GetAlpha() > 100);
    CHECK(shaft.GetAlpha() > 100);
    CHECK(wing.GetAlpha() > 100);
    CHECK(laser.GetAlpha() > 100);
  }
  GdiplusShutdown(gdip);
}
#endif
int main() {
  geometry();
#ifdef _WIN32
  raster();
  pressureRaster();
  glyphPlacement();
  std::cout << "Smooth geometry, native GDI+ raster, and DPI icon placement tests passed.\n";
#else
  std::cout << "Smooth geometry tests passed (native raster tests require Windows).\n";
#endif
}
