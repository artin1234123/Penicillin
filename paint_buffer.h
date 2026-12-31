#pragma once
#include <windows.h>

namespace inkPaint {

// Rendering remains private until present(): neither constructing the buffer nor
// drawing into it changes the window. Dimensions and dirty rectangles are pixels.
class Buffer {
public:
  using BitmapFactory = HBITMAP (WINAPI *)(HDC, int, int);

  Buffer(HDC target, int width, int height,
         BitmapFactory makeBitmap = CreateCompatibleBitmap)
      : target_(target), width_(width), height_(height) {
    if (!target || width <= 0 || height <= 0) return;
    memory_ = CreateCompatibleDC(target);
    if (!memory_) return;
    bitmap_ = makeBitmap(target, width, height);
    if (!bitmap_) return;
    previous_ = SelectObject(memory_, bitmap_);
    if (!previous_ || previous_ == HGDI_ERROR) {
      previous_ = nullptr;
      return;
    }
    ready_ = true;
  }
  ~Buffer() {
    if (previous_) SelectObject(memory_, previous_);
    if (bitmap_) DeleteObject(bitmap_);
    if (memory_) DeleteDC(memory_);
  }
  Buffer(const Buffer&) = delete;
  Buffer& operator=(const Buffer&) = delete;

  explicit operator bool() const { return ready_; }
  HDC dc() const { return ready_ ? memory_ : nullptr; }

  bool present(const RECT &dirty) {
    if (!ready_) return false;
    const RECT bounds{0, 0, width_, height_};
    RECT update{};
    if (!IntersectRect(&update, &dirty, &bounds)) return true;
    const int sourceState = SaveDC(memory_);
    const int targetState = SaveDC(target_);
    if (!sourceState || !targetState) {
      if (sourceState) RestoreDC(memory_, sourceState);
      if (targetState) RestoreDC(target_, targetState);
      return false;
    }
    PixelCoordinates(memory_);
    PixelCoordinates(target_);
    // The target's BeginPaint clip remains intact, including nonrectangular
    // update/window regions. Never copy an unfinished frame in multiple pieces.
    const bool copied = BitBlt(target_, update.left, update.top,
                              update.right-update.left, update.bottom-update.top,
                              memory_, update.left, update.top, SRCCOPY) != FALSE;
    RestoreDC(memory_, sourceState);
    RestoreDC(target_, targetState);
    return copied;
  }

  static void PixelCoordinates(HDC dc) {
    if (GetGraphicsMode(dc) == GM_ADVANCED) {
      const XFORM identity{1, 0, 0, 1, 0, 0};
      SetWorldTransform(dc, &identity);
    }
    SetMapMode(dc, MM_TEXT);
    SetWindowOrgEx(dc, 0, 0, nullptr);
    SetViewportOrgEx(dc, 0, 0, nullptr);
  }

private:
  HDC target_ = nullptr, memory_ = nullptr;
  HBITMAP bitmap_ = nullptr;
  HGDIOBJ previous_ = nullptr;
  int width_ = 0, height_ = 0;
  bool ready_ = false;
};

// Allocation/transfer failures still paint a functional window. The direct
// fallback is used only on failure, and restores the caller's DC state.
template<class Draw>
bool Paint(HDC target, const RECT &client, const RECT &dirty, Draw draw,
           Buffer::BitmapFactory makeBitmap = CreateCompatibleBitmap) {
  if (!target || client.right <= 0 || client.bottom <= 0) return false;
  Buffer buffer(target, client.right, client.bottom, makeBitmap);
  if (buffer) {
    draw(buffer.dc());
    if (buffer.present(dirty)) return true;
  }
  const int saved = SaveDC(target);
  if (!saved) return false;
  Buffer::PixelCoordinates(target);
  draw(target);
  RestoreDC(target, saved);
  return false;
}

} // namespace inkPaint
