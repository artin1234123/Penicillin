#include "../ink_render.h"
#include <cstdlib>
#include <iostream>
#include <set>

#define CHECK(...) do { if (!(__VA_ARGS__)) { \
  std::cerr << "FAIL " << __LINE__ << ": " #__VA_ARGS__ "\n"; std::exit(1); } } while (false)
#ifdef _WIN32
using namespace Gdiplus;
using namespace ink;
static void raster() {
  GdiplusStartupInput input;
  ULONG_PTR gdip = 0;
  CHECK(GdiplusStartup(&gdip, &input, nullptr) == Ok);
  {
    Bitmap image(384, 256, PixelFormat32bppARGB);
    auto draw = [&](const Stroke &s) {
      Graphics g(&image);
      g.Clear(Color(0, 0, 0, 0));
      inkRender::DrawStroke(g, s);
      CHECK(g.GetLastStatus() == Ok);
    };
    auto alpha = [&](int x, int y) {
      Color p; CHECK(image.GetPixel(x, y, &p) == Ok); return unsigned(p.GetAlpha());
    };
    auto signature = [&]() {
      std::uint64_t hash = 1469598103934665603ULL;
      unsigned maximum = 0, painted = 0, edges = 0;
      for (int y = 0; y < 256; ++y)
        for (int x = 0; x < 384; ++x) {
          const auto a = alpha(x, y);
          maximum = std::max(maximum, a);
          painted += a > 0;
          edges += a > 0 && a < 90;
          hash = (hash ^ a) * 1099511628211ULL;
        }
      CHECK(maximum >= 92 && maximum <= 98);
      CHECK(painted > 100 && edges > 10);
      return hash;
    };
    Stroke s{Tool::Line, 0x60ff4060U, 4, {{64, 120}, {288, 120}}};
    s.style.start = EndMarker::None;
    std::set<std::uint64_t> patterns;
    for (int pattern = 0; pattern <= int(LinePattern::Wave); ++pattern) {
      s.style.pattern = LinePattern(pattern);
      draw(s);
      CHECK(patterns.insert(signature()).second);
      if (s.style.pattern == LinePattern::Dash) {
        CHECK(alpha(72, 120) >= 90);
        CHECK(alpha(84, 120) == 0);
      }
    }
    s.style.pattern = LinePattern::Solid;
    s.width = 8;
    std::set<std::uint64_t> markers;
    for (int marker = int(EndMarker::None); marker <= int(EndMarker::Circle); ++marker) {
      s.style.start = s.style.end = EndMarker(marker);
      draw(s);
      CHECK(markers.insert(signature()).second);
      if (s.style.end == EndMarker::ReverseTriangle)
        CHECK(alpha(298, 120) >= 90);
      if (s.style.end == EndMarker::Triangle) {
        CHECK(alpha(298, 120) == 0);
        CHECK(alpha(62, 120) == 0); // No rounded shaft cap beyond pointed start.
        CHECK(alpha(290, 120) == 0); // No rounded shaft cap beyond pointed end.
      }
      if (s.style.end == EndMarker::Open) {
        CHECK(alpha(76, 126) > 40);
        CHECK(alpha(276, 126) > 40);
      }
    }
    Stroke flat{Tool::Pencil, 0x60ff4060U, 24, {{64, 120}, {288, 120}}};
    flat.style.nib = Nib::Flat;
    flat.style.nibAngle = 0;
    draw(flat);
    signature();
    int thin = 0;
    for (int y = 0; y < 256; ++y) thin += alpha(150, y) > 40;
    flat.points = {{180, 40}, {180, 200}};
    draw(flat);
    int broad = 0;
    for (int x = 0; x < 384; ++x) broad += alpha(x, 120) > 40;
    CHECK(thin >= 2 && broad >= thin * 4);
    flat.width = 32;
    flat.style.nibAngle = 90;
    flat.points = {{64, 120, .2f}, {288, 120, 1.f}};
    draw(flat);
    signature();
    int light = 0, heavy = 0;
    for (int y = 0; y < 256; ++y) {
      light += alpha(90, y) > 40;
      heavy += alpha(260, y) > 40;
    }
    CHECK(heavy > light * 2);
    flat.style.nibAngle = 45;
    flat.points = {{70, 40, .2f}, {280, 200, 1.f}, {70, 200, .5f},
                    {280, 40, .8f}, {70, 40, .2f}};
    draw(flat);
    signature(); // One blend even where the swept flat nib crosses itself.
  }
  GdiplusShutdown(gdip);
}
#endif
int main() {
#ifdef _WIN32
  raster();
  std::cout << "Native pattern, endpoint, flat-nib pressure and alpha raster tests passed.\n";
#else
  std::cout << "Native style raster tests require Windows.\n";
#endif
}
