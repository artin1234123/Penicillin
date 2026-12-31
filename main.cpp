#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "core.h"
#include <algorithm>
#include <cmath>
#include <commdlg.h>
#include <commctrl.h>
#include <fstream>
#include <iterator>
#include <utility>
#include <shlobj.h>
#include <shellapi.h>
#include <gdiplus.h>
#include <sstream>
#include <string>
#include <vector>
#include <windowsx.h>
#include "cursors_win.h"
#include "ink_render.h"
#include "shortcuts_win.h"
#include "ui_glyph.h"
#include "paint_buffer.h"
#include "profile_win.h"
#include "interaction_core.h"
#include "tool_settings_win.h"
#include "library_win.h"
#include "math_win.h"
#include <memory>
#include <cstring>
#include <cwctype>
#include <cstdint>
#include <deque>
using namespace Gdiplus;
using ink::Stroke;
using ink::Tool;
static HWND overlay, bar, panel, tooltip;
static bool recoveryWarningShown = false;
static inkCursor::Cache cursorCache;
static HDC canvasDC = nullptr;
static HBITMAP canvasBitmap = nullptr;
static HGDIOBJ canvasOld = nullptr;
static void *canvasBits = nullptr;
static int canvasW = 0, canvasH = 0;
static bool renderQueued = false;
static HINSTANCE instance;
static ULONG_PTR gdip;
static ink::Document doc;
static Tool tool = Tool::Mouse;
static unsigned color = 0xFFFF4665;
static float thickness = 4; // Eraser width and legacy shared-width preference.
static inkSettings::Preferences toolPreferences;
static ULONGLONG lastLaserInput=0, straightenStarted=0;
static bool straightenWaiting=false;
static inkKeys::Binding straightenBinding{};
static inkInteraction::PenPause penPause;
static bool magnetStart = false, magnetEnd = false;
static constexpr UINT_PTR PenPauseTimer = 13, ShapesMenuTimer = 14;
static bool shapesMenuPending = false;
static void CancelShapesMenu() {
  if (!shapesMenuPending) return;
  KillTimer(bar, ShapesMenuTimer);
  shapesMenuPending = false;
}
static bool HasToolSettings(Tool target) {
  return ink::isFreehand(target) || target==Tool::Line || target==Tool::Arrow ||
         inkSettings::isShapeTool(target);
}
static float ActiveWidth() {
  return HasToolSettings(tool) ? inkSettings::forTool(toolPreferences,tool).width : thickness;
}
static void ChangeWidth(float delta) {
  float &width=HasToolSettings(tool)?inkSettings::forTool(toolPreferences,tool).width:thickness;
  width=std::clamp(width+delta,1.f,80.f);
}
static unsigned CursorColor() { return tool==Tool::Laser?toolPreferences.laser.color:color; }
static Stroke pending;
static bool drawing = false, collapsed = false, penActive = false,
            dirty = false, modal = false;
static int sw, sh;
static UINT32 penId = 0;
static ULONGLONG lastPenEvent = 0;
static std::wstring dataDir, currentFile;
static std::wstring status = L"Mouse | ink stays visible";
static bool historyContainsOpen = false;
static const int BW = 430, BH = 526;
static const int STRIP_W = 64, STRIP_H = 880, TAB_H = 80;
static int hoveredTool = -1;
static UINT uiDpi = 96;
static UINT FitToolbarDpiForHeight(UINT requested, int height) {
  const int available=std::max(1,height-24);
  const UINT fitting=std::max(1u,static_cast<UINT>(available*96/STRIP_H));
  return std::min(requested?requested:96u,fitting);
}
static UINT FittedDpi(UINT requested) {
  RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
  return FitToolbarDpiForHeight(requested,static_cast<int>(work.bottom-work.top));
}
static int Scale(int v) { return MulDiv(v, static_cast<int>(uiDpi), 96); }
static POINT UiPoint(LPARAM l) {
  return {MulDiv(GET_X_LPARAM(l),96,static_cast<int>(uiDpi)),
          MulDiv(GET_Y_LPARAM(l),96,static_cast<int>(uiDpi))};
}
static void LogicalDC(HDC dc) {
  SetMapMode(dc, MM_ANISOTROPIC);
  SetWindowExtEx(dc, 96, 96, nullptr);
  SetViewportExtEx(dc, static_cast<int>(uiDpi), static_cast<int>(uiDpi), nullptr);
}
static inkKeys::ShortcutManager shortcuts;
static HWND previousForeground = nullptr;
static bool IsShortcutWindow(HWND h) {
  return h && (h == bar || h == overlay || h == panel);
}
static void FocusDrawingShortcuts() {
  if (!bar || modal || tool == Tool::Mouse || !shortcuts.hasLocalBindings()) return;
  const HWND foreground = GetForegroundWindow();
  if (!IsShortcutWindow(foreground) && SetForegroundWindow(bar)) previousForeground = foreground;
}
static void ReturnDrawingShortcutFocus() {
  const HWND previous = std::exchange(previousForeground, nullptr);
  if (IsShortcutWindow(GetForegroundWindow()) && IsWindow(previous)) SetForegroundWindow(previous);
}
static bool inkHidden = false, sceneDirty = true;
static int boardMode = 0; // 0 desktop, 1 white, 2 dark; hidden in mouse mode.
static int savedX = 20, savedY = 20;
static std::unique_ptr<Bitmap> settledInk;
struct LaserStroke { Stroke stroke; ULONGLONG time; };
static std::deque<LaserStroke> laserStrokes;
static HWND toast = nullptr;
static std::wstring toastLast;
static void NotifyStatus();
static std::vector<unsigned> favorites = {
    0xFFFF4665, 0xFFFF9944, 0xFFFFD84D, 0xFF77DD66, 0xFF39D5C6, 0xFF55AAFF,
    0xFFA98BFF, 0xFFFF85CE, 0xFFFFFFFF, 0xFF171923, 0xFF949AA7, 0xFF704DFF};
struct Button {
  int id;
  RECT r;
  std::wstring label;
};
static std::vector<Button> buttons, slimButtons;
static void TogglePanel();
static void PositionPanel();
static void RefreshTooltips();
static void RepaintUI() {
  if (bar)
    InvalidateRect(bar, nullptr, FALSE);
  if (panel)
    InvalidateRect(panel, nullptr, FALSE);
  NotifyStatus();
}
static LRESULT CALLBACK ToastProc(HWND h,UINT m,WPARAM w,LPARAM l) {
  if(m==WM_NCHITTEST) return HTTRANSPARENT;
  if(m==WM_ERASEBKGND) return 1;
  if(m==WM_PAINT) {
    PAINTSTRUCT ps; HDC target=BeginPaint(h,&ps);
    RECT client{}; GetClientRect(h,&client);
    inkPaint::Paint(target,client,ps.rcPaint,[&](HDC dc) {
    RECT r=client;
    HBRUSH bg=CreateSolidBrush(RGB(29,43,59)); FillRect(dc,&r,bg); DeleteObject(bg);
    SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(245,248,251));
    HFONT font=CreateFontW(-Scale(13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
      OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    auto old=SelectObject(dc,font); InflateRect(&r,-Scale(12),-Scale(6));
    DrawTextW(dc,status.c_str(),-1,&r,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    SelectObject(dc,old); DeleteObject(font);
    });
    EndPaint(h,&ps); return 0;
  }
  return DefWindowProcW(h,m,w,l);
}
static void NotifyStatus() {
  if(!bar || !IsWindowVisible(bar) || status==toastLast || modal) return;
  toastLast=status;
  if(panel && IsWindowVisible(panel)) return;
  if(!toast) {
    WNDCLASSW wc{}; wc.hInstance=instance; wc.lpfnWndProc=ToastProc; wc.lpszClassName=L"Penicillin.Toast";
    RegisterClassW(&wc);
    toast=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,
      wc.lpszClassName,L"",WS_POPUP,0,0,Scale(340),Scale(38),bar,nullptr,instance,nullptr);
  }
  RECT r{},work{}; GetWindowRect(bar,&r); SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
  int x=r.right+Scale(10); if(x+Scale(340)>work.right) x=std::max((int)work.left,(int)r.left-Scale(350));
  const int y=std::clamp((int)r.top,(int)work.top,std::max((int)work.top,(int)work.bottom-Scale(38)));
  SetWindowPos(toast,HWND_TOPMOST,x,y,Scale(340),Scale(38),SWP_NOACTIVATE);
  InvalidateRect(toast,nullptr,FALSE); ShowWindow(toast,SW_SHOWNOACTIVATE); SetTimer(bar,9,1800,nullptr);
}
static void Render();
static void SetTool(Tool);
static void SaveRecovery();
static int GuardedBox(HWND owner, const wchar_t *text, const wchar_t *title,
                      UINT flags) {
  const bool previous = modal;
  modal = true;
  const int answer = MessageBoxW(owner, text, title, flags);
  modal = previous;
  return answer;
}
static void Error(const wchar_t *text) {
  GuardedBox(bar, text, L"Penicillin", MB_OK | MB_ICONWARNING | MB_TOPMOST);
}
static void Changed() {
  dirty = true;
  sceneDirty = true;
  SetTimer(bar, 7, 700, nullptr);
  Render();
  RepaintUI();
}
static std::wstring Path(const wchar_t *name) { return dataDir + L"\\" + name; }
static std::wstring TempName(const std::wstring &target) {
  static unsigned serial = 0;
  return target + L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
         std::to_wstring(GetTickCount64()) + L"." + std::to_wstring(++serial) +
         L".tmp";
}
static bool WriteText(const std::wstring &name, const std::string &text) {
  std::wstring tmp = TempName(name);
  HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE)
    return false;
  DWORD n = 0;
  bool ok = WriteFile(f, text.data(), (DWORD)text.size(), &n, nullptr) &&
            n == text.size();
  if (ok)
    ok = FlushFileBuffers(f);
  CloseHandle(f);
  if (ok)
    ok = MoveFileExW(tmp.c_str(), name.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
  if (!ok)
    DeleteFileW(tmp.c_str());
  return ok;
}
static bool ReadText(const std::wstring &name, std::string &text) {
  HANDLE f = CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE)
    return false;
  LARGE_INTEGER s{};
  if (!GetFileSizeEx(f, &s) || s.QuadPart > 32 * 1024 * 1024 ||
      s.QuadPart < 0) {
    CloseHandle(f);
    return false;
  }
  text.resize((size_t)s.QuadPart);
  DWORD n = 0;
  bool ok = ReadFile(f, text.data(), (DWORD)text.size(), &n, nullptr) &&
            n == text.size();
  CloseHandle(f);
  return ok;
}
static void SaveRecovery() {
  if (!dirty)
    return;
  if(drawing) { SetTimer(bar,7,700,nullptr); return; }
  if (WriteText(Path(L"recovery.bzink"), doc.serialize())) {
    dirty = false;
    recoveryWarningShown = false;
  } else {
    status = L"Recovery save failed. Use Save.";
    if (!recoveryWarningShown) {
      recoveryWarningShown = true;
      Error(L"Automatic recovery could not be saved. Your drawing remains in "
            L"memory. Use Save to keep a copy in a writable folder before "
            L"exiting.");
    }
  }
  RepaintUI();
}
static void Settings(bool save) {
  if (save) {
    std::ostringstream s;
    s << thickness << ' ' << color << '\n';
    for (auto c : favorites)
      s << c << ' ';
    RECT r{};
    if (bar && GetWindowRect(bar, &r)) { savedX=r.left; savedY=r.top; }
    s << '\n' << savedX << ' ' << savedY << ' ' << collapsed << '\n';
    WriteText(Path(L"settings.txt"), s.str());
    if(!WriteText(Path(L"tools-v16.txt"),inkSettings::serialize(toolPreferences)))
      status=L"Tool settings could not be saved";
  } else {
    std::string t;
    const bool restoredNew=ReadText(Path(L"tools-v16.txt"),t) && inkSettings::parse(t,toolPreferences);
    const bool restoredLineStyles=restoredNew ||
      (ReadText(Path(L"tools-v15.txt"),t) && inkSettings::parse(t,toolPreferences));
    const bool restoredTools=restoredLineStyles ||
      (ReadText(Path(L"tools-v14.txt"),t) && inkSettings::parse(t,toolPreferences));
    if (ReadText(Path(L"settings.txt"), t)) {
      std::istringstream s(t);
      float w;
      unsigned c;
      if (s >> w >> c && std::isfinite(w) && w >= 1 && w <= 80) {
        thickness = w;
        color = c | 0xFF000000;
      }
      for (auto &v : favorites) {
        if (!(s >> c))
          break;
        v = c | 0xFF000000;
      }
      int x=20,y=20,fold=0;
      if (s >> x >> y >> fold) { savedX=x; savedY=y; collapsed=fold!=0; }
    }
    if(!restoredNew) toolPreferences.shapes.width = thickness;
    if(!restoredTools) {
      toolPreferences.pen.width=thickness;
      toolPreferences.highlighter.width=std::min(80.f,std::max(12.f,thickness*4));
      toolPreferences.laser.width=thickness;
    }
    if(!restoredLineStyles) {
      toolPreferences.line.width=thickness;
      toolPreferences.arrow.width=thickness;
    }
  }
}
static void QueueRender();
#include "selection_ui.h"
static void DrawStroke(Graphics &g, const Stroke &stroke) {
  inkRender::DrawStroke(g, stroke);
}
static void FreeCanvas() {
  settledInk.reset();
  sceneDirty = true;
  if (canvasDC) {
    SelectObject(canvasDC, canvasOld);
    DeleteObject(canvasBitmap);
    DeleteDC(canvasDC);
  }
  canvasDC = nullptr;
  canvasBitmap = nullptr;
  canvasBits = nullptr;
  canvasW = canvasH = 0;
}
static void QueueRender() {
  if (!renderQueued) {
    renderQueued = true;
    SetTimer(bar, 8, 16, nullptr);
  }
}
static void Render() {
  const auto now=GetTickCount64();
  if(inkInteraction::laserExpired(now,lastLaserInput,drawing && tool==Tool::Laser,
                                 inkSettings::laserIdleMilliseconds(toolPreferences)))
    laserStrokes.clear();
  if (!overlay || inkHidden || sw <= 0 || sh <= 0) return;
  HDC screen=GetDC(nullptr);
  if (canvasW != sw || canvasH != sh || !settledInk) {
    FreeCanvas();
    canvasDC=CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=sw; bi.bmiHeader.biHeight=-sh;
    bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32;
    bi.bmiHeader.biCompression=BI_RGB;
    canvasBitmap=CreateDIBSection(screen,&bi,DIB_RGB_COLORS,&canvasBits,nullptr,0);
    if (!canvasBitmap || !canvasDC) {
      if (canvasBitmap) DeleteObject(canvasBitmap);
      if (canvasDC) DeleteDC(canvasDC);
      canvasDC=nullptr; canvasBitmap=nullptr;
      ReleaseDC(nullptr,screen); return;
    }
    canvasOld=SelectObject(canvasDC,canvasBitmap);
    canvasW=sw; canvasH=sh;
    settledInk=std::make_unique<Bitmap>(sw,sh,PixelFormat32bppPARGB);
  }
  if (sceneDirty) {
    Graphics cached(settledInk.get());
    cached.SetCompositingMode(CompositingModeSourceCopy);
    cached.Clear(Color(0,0,0,0));
    cached.SetCompositingMode(CompositingModeSourceOver);
    for (const auto &stroke:doc.strokes) DrawStroke(cached,stroke);
    sceneDirty=false;
  }
  {
    Bitmap image(sw,sh,sw*4,PixelFormat32bppPARGB,(BYTE*)canvasBits);
    Graphics g(&image);
    g.Clear(tool!=Tool::Mouse && boardMode==1 ? Color(255,250,251,253) :
            tool!=Tool::Mouse && boardMode==2 ? Color(255,24,30,43) :
            tool==Tool::Mouse ? Color(0,0,0,0) : Color(1,0,0,0));
    if(selectionPreview.empty()) g.DrawImage(settledInk.get(),0,0);
    else for(const auto &stroke:selectionPreview) DrawStroke(g,stroke);
    for (const auto &laser:laserStrokes) DrawStroke(g,laser.stroke);
    if (drawing && tool!=Tool::Eraser && tool!=Tool::Lasso) DrawStroke(g,pending);
    DrawSelection(g);
    if (drawing && tool == Tool::Line && !pending.points.empty()) {
      Pen marker(Color(245, 0, 149, 154), 2.f);
      g.SetSmoothingMode(SmoothingModeAntiAlias);
      auto drawMagnet = [&](ink::Point p) { g.DrawEllipse(&marker,p.x-6,p.y-6,12.f,12.f); };
      if (magnetStart) drawMagnet(pending.points.front());
      if (magnetEnd) drawMagnet(pending.points.back());
    }
    if(drawing && (pending.tool==Tool::Line || pending.tool==Tool::Arrow) && pending.points.size()>=2) {
      const auto end=pending.points.back();
      std::wostringstream text; text.imbue(std::locale::classic()); text<<std::fixed<<std::setprecision(1)
        <<inkInteraction::angleDegrees(pending.points.front(),end)<<L"\u00b0  |  Shift: 15\u00b0";
      const float x=std::clamp(end.x+18.f,0.f,std::max(0.f,float(sw)-190.f));
      const float y=std::clamp(end.y+20.f,0.f,std::max(0.f,float(sh)-34.f));
      SolidBrush bg(Color(235,28,43,58)),fg(Color(255,255,255,255));
      g.FillRectangle(&bg,x,y,188.f,30.f);
      Font font(L"Segoe UI",12.f,FontStyleRegular,UnitPixel);
      g.DrawString(text.str().c_str(),-1,&font,PointF(x+8,y+7),&fg);
    }
  }
  POINT dst{0,0},src{0,0}; SIZE size{sw,sh};
  BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
  UpdateLayeredWindow(overlay,screen,&dst,&size,canvasDC,&src,0,&blend,ULW_ALPHA);
  ReleaseDC(nullptr,screen);
}
static const wchar_t *ToolName(Tool t) {
  switch (t) {
  case Tool::Pencil:
    return L"Pen";
  case Tool::Highlighter: return L"Highlighter";
  case Tool::Arrow: return L"Arrow";
  case Tool::Laser: return L"Laser";
  case Tool::Lasso: return L"Lasso selection";
  case Tool::Eraser:
    return L"Eraser";
  case Tool::Line:
    return L"Line";
  case Tool::Circle:
    return L"Circle";
  case Tool::Square:
    return L"Square";
  case Tool::Rectangle:
    return L"Rectangle";
  default:
    return L"Mouse";
  }
}
static void EndDraw(bool commit = true) {
  if (!drawing) return;
  drawing=false; penActive=false; ReleaseCapture();
  straightenWaiting=false; KillTimer(bar,12); KillTimer(bar,PenPauseTimer);
  magnetStart = magnetEnd = false;
  if(tool==Tool::Lasso) { SelectionFinish(commit); if(dirty) SetTimer(bar,7,700,nullptr); return; }
  if (tool==Tool::Laser) {
    if(commit && !pending.points.empty()) {
      lastLaserInput=GetTickCount64();
      laserStrokes.push_back({std::move(pending),lastLaserInput});
      // Bound transient memory even during a long uninterrupted presentation.
      std::size_t laserPoints=0;
      for(const auto &entry:laserStrokes) laserPoints+=entry.stroke.points.size();
      while(laserStrokes.size()>2000 || laserPoints>ink::Document::maxPoints) {
        laserPoints-=laserStrokes.front().stroke.points.size(); laserStrokes.pop_front();
      }
      SetTimer(bar,11,30,nullptr);
    }
    if(dirty) SetTimer(bar,7,700,nullptr);
    pending.points.clear(); Render(); return;
  }
  const bool rejected=commit && tool!=Tool::Eraser && !pending.points.empty() &&
    (ink::isFreehand(tool) || pending.points.size()==2) && !doc.commit(pending);
  doc.endGroup(); pending.points.clear(); Changed();
  if(rejected) Error(L"Drawing limit reached. Save your drawing, then clear to continue.");
}
static void ApplyOverlay() {
  LONG_PTR style=GetWindowLongPtrW(overlay,GWL_EXSTYLE);
  if(tool==Tool::Mouse) style|=WS_EX_TRANSPARENT;
  else style&=~static_cast<LONG_PTR>(WS_EX_TRANSPARENT);
  SetWindowLongPtrW(overlay,GWL_EXSTYLE,style);
  if(inkHidden) ShowWindow(overlay,SW_HIDE);
  else {
    Render(); ShowWindow(overlay,SW_SHOWNOACTIVATE);
    SetWindowPos(overlay,HWND_TOPMOST,0,0,sw,sh,SWP_NOACTIVATE);
  }
  SetWindowPos(bar,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
  PositionSelectionBar();
}
static void SetTool(Tool t) {
  EndDraw();
  if(t!=Tool::Lasso) ClearSelection();
  tool=t;
  if (t == Tool::Circle) toolPreferences.shape = inkSettings::Shape::Circle;
  if (t == Tool::Square) toolPreferences.shape = inkSettings::Shape::Square;
  if (t == Tool::Rectangle) toolPreferences.shape = inkSettings::Shape::Rectangle;
  if(t!=Tool::Mouse) inkHidden=false;
  ApplyOverlay();
  if (t == Tool::Mouse) ReturnDrawingShortcutFocus();
  else FocusDrawingShortcuts();
  status=t==Tool::Mouse ? (inkHidden ? L"Ink hidden | desktop is free" : L"Mouse | ink stays visible") :
         std::wstring(ToolName(t))+L" | "+std::to_wstring((int)ActiveWidth())+L" px";
  SetCursor(t==Tool::Mouse ? LoadCursorW(nullptr,IDC_ARROW) : cursorCache.get(t,overlay,CursorColor()));
  RepaintUI();
}
static void BeginDraw(ink::Point p) {
  if(modal || tool==Tool::Mouse || drawing) return;
  CancelShapesMenu();
  FocusDrawingShortcuts();
  KillTimer(bar,7);
  drawing=true;
  if(panel) ShowWindow(panel,SW_HIDE);
  SetCapture(overlay);
  if(tool==Tool::Lasso) { SelectionBegin(p); Render(); return; }
  ClearSelection();
  unsigned strokeColor=color; float width=thickness;
  if(HasToolSettings(tool)) {
    const auto &settings=inkSettings::forTool(toolPreferences,tool);
    strokeColor=inkSettings::withOpacity(tool==Tool::Laser?settings.color:color,settings.opacity);
    width=settings.width;
  }
  if(tool==Tool::Laser) {
    if(inkInteraction::laserExpired(GetTickCount64(),lastLaserInput,false,
                                   inkSettings::laserIdleMilliseconds(toolPreferences))) laserStrokes.clear();
    lastLaserInput=GetTickCount64();
  }
  if (tool == Tool::Line && toolPreferences.lineSnap) {
    const auto magnet = inkInteraction::magnetize(p, doc.strokes, std::max(7,Scale(12)));
    p = magnet.point;
    magnetStart = magnet.snapped;
  }
  if(tool!=Tool::Pencil || !toolPreferences.pen.pressure) p.pressure=1;
  pending={tool,strokeColor,std::min(width,80.f),{p}};
  if(HasToolSettings(tool)) pending.style=inkSettings::forTool(toolPreferences,tool).style;
  if (tool == Tool::Pencil) {
    penPause.reset(p, GetTickCount64());
    SetTimer(bar, PenPauseTimer, 50, nullptr);
  }
  if(tool==Tool::Eraser) {
    doc.beginGroup();
    if(doc.eraseAt(p,std::max(8.f,thickness))) Changed();
  } else Render();
}
static void UpdatePenPause(ULONGLONG now);
static void MoveDraw(ink::Point p) {
  if(modal || !drawing) return;
  if(tool==Tool::Lasso) { SelectionMove(p); return; }
  // Pointer input may be dispatched before a pending Windows timer tick.
  if (pending.tool == Tool::Pencil) UpdatePenPause(GetTickCount64());
  if(tool!=Tool::Pencil || !toolPreferences.pen.pressure) p.pressure=1;
  if(tool==Tool::Laser && ink::distance(p,pending.points.back())>=.25) lastLaserInput=GetTickCount64();
  if(tool==Tool::Eraser) {
    const auto last=pending.points.back();
    const int steps=std::max(1,(int)std::ceil(ink::distance(last,p)/6.0));
    bool erased=false;
    for(int i=1;i<=steps;++i) {
      const float f=(float)i/steps;
      erased=doc.eraseAt({last.x+(p.x-last.x)*f,last.y+(p.y-last.y)*f},
                         std::max(8.f,thickness)) || erased;
    }
    pending.points.back()=p;
    if(erased) { dirty=true; sceneDirty=true; SetTimer(bar,7,700,nullptr); QueueRender(); }
  } else if(ink::isFreehand(pending.tool)) {
    if (pending.tool == Tool::Pencil) penPause.move(p, GetTickCount64());
    if((ink::distance(p,pending.points.back())>=0.25 || std::abs(p.pressure-pending.points.back().pressure)>.02f)
        && pending.points.size()<ink::Document::maxPoints)
      pending.points.push_back(p);
    QueueRender();
  } else {
    if (tool == Tool::Line && toolPreferences.lineSnap) {
      const auto magnet = inkInteraction::magnetize(p, doc.strokes, std::max(7,Scale(12)),
                                                   &pending.points.front());
      p = magnet.point;
      magnetEnd = magnet.snapped;
    }
    if((pending.tool==Tool::Line || pending.tool==Tool::Arrow) && !magnetEnd)
      p=inkInteraction::snapLine(pending.points.front(),p,(GetAsyncKeyState(VK_SHIFT)&0x8000)!=0);
    if(pending.points.size()<2) pending.points.push_back(p);
    else pending.points.back()=p;
    QueueRender();
  }
}
static void StraightenPendingPen() {
  if (!inkInteraction::straighten(pending)) return;
  straightenWaiting = false;
  KillTimer(bar, 12);
  KillTimer(bar, PenPauseTimer);
  status = L"Stroke straightened | release the pen to finish";
  Render(); RepaintUI();
}
static void UpdatePenPause(ULONGLONG now) {
  if (drawing && !modal && penPause.ready(pending, now)) StraightenPendingPen();
}
static void UpdateStraightenHold(ULONGLONG now,bool held) {
  if(!straightenWaiting) return;
  if(!held || !drawing || tool!=Tool::Pencil) { straightenWaiting=false; KillTimer(bar,12); }
  else if(now>=straightenStarted && now-straightenStarted>=inkInteraction::straightenHoldMs) {
    StraightenPendingPen();
  }
}
static bool FileDialog(bool save, std::wstring &path, const wchar_t *filter,
                       const wchar_t *ext) {
  wchar_t name[32768] = {};
  if (!path.empty())
    wcsncpy(name, path.c_str(), 32767);
  OPENFILENAMEW of{};
  of.lStructSize = sizeof(of);
  of.hwndOwner = bar;
  of.lpstrFilter = filter;
  of.lpstrFile = name;
  of.nMaxFile = 32768;
  of.lpstrDefExt = ext;
  of.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
             (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
  bool shown = !inkHidden;
  ShowWindow(overlay, SW_HIDE);
  if(selectionBar) ShowWindow(selectionBar,SW_HIDE);
  modal = true;
  BOOL result = save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of);
  modal = false;
  if (shown)
    ApplyOverlay();
  if (result)
    path = name;
  return result;
}
static void SaveFile(bool saveAs = false) {
  EndDraw();
  std::wstring p = currentFile.empty() ? L"Drawing.bzink" : currentFile;
  if ((!saveAs && !currentFile.empty()) || FileDialog(true, p, L"Editable drawing (*.bzink)\0*.bzink\0\0",
                 L"bzink")) {
    if (WriteText(p, doc.serialize())) {
      currentFile = p;
      status = L"Editable drawing saved";
    } else
      Error(L"The file could not be saved. Choose a writable folder.");
  }
}
static void LoadFile() {
  EndDraw();
  std::wstring p;
  if (FileDialog(false, p, L"Editable drawing (*.bzink)\0*.bzink\0\0",
                 L"bzink")) {
    std::string t;
    if (ReadText(p, t) && doc.load(t)) {
      ClearSelection();
      historyContainsOpen = true;
      currentFile = p;
      Changed();
      status = L"Drawing loaded | Undo restores previous drawing";
    } else
      Error(L"This drawing is invalid, too large, or cannot be opened. Your "
            L"current drawing has not changed.");
  }
}
static bool SavePng(Bitmap &image,const std::wstring &path) {
  UINT count=0,size=0; GetImageEncodersSize(&count,&size);
  std::vector<BYTE> bytes(size);
  auto codecs=reinterpret_cast<ImageCodecInfo*>(bytes.data());
  if(!size || GetImageEncoders(count,size,codecs)!=Ok) return false;
  for(UINT i=0;i<count;++i) if(wcscmp(codecs[i].MimeType,L"image/png")==0) {
    const auto tmp=TempName(path);
    if(image.Save(tmp.c_str(),&codecs[i].Clsid,nullptr)!=Ok) { DeleteFileW(tmp.c_str()); return false; }
    const bool ok=MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
    if(!ok) DeleteFileW(tmp.c_str());
    return ok;
  }
  return false;
}
static bool CopyBitmap(Bitmap &image) {
  HBITMAP bitmap=nullptr;
  if(image.GetHBITMAP(Color(255,255,255,255),&bitmap)!=Ok) return false;
  if(!OpenClipboard(bar)) { DeleteObject(bitmap); return false; }
  const bool ok=EmptyClipboard() && SetClipboardData(CF_BITMAP,bitmap)!=nullptr;
  CloseClipboard();
  if(!ok) DeleteObject(bitmap);
  return ok;
}
static void Export(int mode=0) { // 0 screen PNG, 1 transparent ink PNG, 2 clipboard
  EndDraw();
  std::wstring path=mode==1 ? L"Ink.png" : L"Screenshot.png";
  if(mode!=2 && !FileDialog(true,path,L"PNG image (*.png)\0*.png\0\0",L"png")) return;
  const bool panelWasVisible=IsWindowVisible(panel)!=FALSE;
  ShowWindow(panel,SW_HIDE); ShowWindow(bar,SW_HIDE); ShowWindow(overlay,SW_HIDE);
  if(selectionBar) ShowWindow(selectionBar,SW_HIDE);
  if(toast) ShowWindow(toast,SW_HIDE);
  Bitmap image(sw,sh,PixelFormat32bppPARGB);
  bool ok=image.GetLastStatus()==Ok;
  {
    Graphics g(&image);
    g.Clear(mode==1 ? Color(0,0,0,0) : Color(255,255,255,255));
    if(mode!=1 && boardMode!=0 && tool!=Tool::Mouse) {
      g.Clear(boardMode==1 ? Color(255,250,251,253) : Color(255,24,30,43));
    } else if(mode!=1) {
      Sleep(100);
      HDC scr=GetDC(nullptr),mem=CreateCompatibleDC(scr);
      HBITMAP bm=CreateCompatibleBitmap(scr,sw,sh);
      HGDIOBJ old=(mem&&bm)?SelectObject(mem,bm):nullptr;
      ok=ok && scr && mem && bm && old && old!=HGDI_ERROR &&
         BitBlt(mem,0,0,sw,sh,scr,0,0,SRCCOPY|CAPTUREBLT);
      if(old && old!=HGDI_ERROR) SelectObject(mem,old);
      if(ok) { Bitmap screen(bm,nullptr); g.DrawImage(&screen,0,0); }
      if(bm) DeleteObject(bm);
      if(mem) DeleteDC(mem);
      if(scr) ReleaseDC(nullptr,scr);
    }
    for(const auto &stroke:doc.strokes) DrawStroke(g,stroke);
  }
  if(ok) ok=mode==2 ? CopyBitmap(image) : SavePng(image,path);
  ShowWindow(bar,SW_SHOWNOACTIVATE); ApplyOverlay();
  if(panelWasVisible) ShowWindow(panel,SW_SHOWNOACTIVATE);
  status=ok ? (mode==2 ? L"Image copied to clipboard" : mode==1 ? L"Transparent ink PNG saved" : L"Screenshot saved") : L"Export failed";
  RepaintUI();
  if(!ok) Error(L"Could not export. Try another folder or retry the clipboard. Protected videos may appear black.");
}
static bool PickColor() {
  static COLORREF custom[16] = {};
  CHOOSECOLORW cc{};
  cc.lStructSize = sizeof(cc);
  cc.hwndOwner = bar;
  cc.rgbResult = RGB((color >> 16) & 255, (color >> 8) & 255, color & 255);
  cc.lpCustColors = custom;
  cc.Flags = CC_FULLOPEN | CC_RGBINIT;
  bool shown = !inkHidden;
  ShowWindow(overlay, SW_HIDE);
  if(selectionBar) ShowWindow(selectionBar,SW_HIDE);
  modal = true;
  BOOL picked = ChooseColorW(&cc);
  modal = false;
  if (picked) {
    color = 0xFF000000 | GetRValue(cc.rgbResult) << 16 |
            GetGValue(cc.rgbResult) << 8 | GetBValue(cc.rgbResult);
    Settings(true);
  }
  if (shown)
    ApplyOverlay();
  return picked!=FALSE;
}
static void MathOrLibrary(int id);
static void ToolOptions(Tool target) {
  if(!HasToolSettings(target) || inkSettings::isShapeTool(target)) return;
  EndDraw(); ShowWindow(overlay,SW_HIDE); if(selectionBar) ShowWindow(selectionBar,SW_HIDE);
  modal=true;
  if(inkSettings::ShowToolSettings(bar,instance,uiDpi,target,toolPreferences,color)) {
    status=std::wstring(ToolName(target))+L" settings saved"; Settings(true);
  }
  modal=false; ApplyOverlay(); RepaintUI();
}
static void ShapesOptions() {
  EndDraw();
  ShowWindow(overlay, SW_HIDE);
  ShowWindow(panel, SW_HIDE);
  if (selectionBar) ShowWindow(selectionBar, SW_HIDE);
  modal = true;
  const bool saved = inkSettings::ShowShapesSettings(bar, instance, uiDpi, toolPreferences, color);
  modal = false;
  ApplyOverlay();
  if (!saved) return;
  Settings(true);
  switch (toolPreferences.shape) {
    case inkSettings::Shape::Circle: SetTool(Tool::Circle); break;
    case inkSettings::Shape::Square: SetTool(Tool::Square); break;
    case inkSettings::Shape::Rectangle: SetTool(Tool::Rectangle); break;
    case inkSettings::Shape::Graph: MathOrLibrary(40); break;
  }
}
static void InsertStrokes(std::vector<Stroke> strokes,bool center) {
  if(strokes.empty()) return;
  std::vector<std::size_t> indices;
  for(std::size_t i=0;i<strokes.size();++i) indices.push_back(i);
  if(center) {
    const auto b=inkSelection::selectedBounds(strokes,indices);
    const float width=std::max(1.f,b.right-b.left),height=std::max(1.f,b.bottom-b.top);
    const float scale=std::min({1.f,sw*.7f/width,sh*.7f/height});
    const ink::Point origin{(b.left+b.right)*.5f,(b.top+b.bottom)*.5f};
    strokes=inkSelection::transformSelection(strokes,indices,origin,sw*.5f-origin.x,sh*.5f-origin.y,scale,0);
  }
  const auto first=doc.strokes.size();
  if(!doc.append(std::move(strokes))) { Error(L"These strokes exceed the drawing limits. Save and clear some ink first."); return; }
  SetTool(Tool::Lasso); selected.clear();
  for(std::size_t i=first;i<doc.strokes.size();++i) selected.push_back(i);
  Changed(); PositionSelectionBar();
  status=L"Inserted and selected | drag to move, corners resize, top handle rotates";
}
static void MathOrLibrary(int id) {
  EndDraw();
  if(id==45 && selected.empty()) { status=L"Use Lasso to select ink before saving to the library"; RepaintUI(); return; }
  if(id!=42) ShowWindow(overlay,SW_HIDE); // Keep handwritten work visible beside the calculator.
  ShowWindow(panel,SW_HIDE);
  if(selectionBar) ShowWindow(selectionBar,SW_HIDE);
  modal=true; std::vector<Stroke> insertion; bool inserted=false;
  if(id==40) {
    const auto &style = toolPreferences.shapes;
    const auto graphColor = inkSettings::withOpacity(color,style.opacity);
    inserted=mathUI::ShowGraph(bar,instance,uiDpi,insertion,graphColor,style.width,style.style.pattern);
    if (inserted) toolPreferences.shape = inkSettings::Shape::Graph;
  }
  if(id==41) inserted=inkLibrary::ShowLibrary(bar,instance,uiDpi,Path(L"library"),insertion);
  if(id==42) mathUI::ShowCalculator(bar,instance,uiDpi);
  if(id==45 && !selected.empty()) {
    if(inkLibrary::SaveSelection(bar,instance,uiDpi,Path(L"library"),inkSelection::extractSelection(doc.strokes,selected)))
      status=L"Selection saved in your library";
  }
  modal=false; ApplyOverlay();
  if(inserted) InsertStrokes(std::move(insertion),id==41);
  PositionSelectionBar(); RepaintUI();
}
static void Help() {
  GuardedBox(bar,
    L"Double-click Pen, Highlighter, Laser, Line, Arrow or Shapes for settings.\n"
    L"Pen offers a round tip or flat calligraphy nib. Lines offer solid, dash, dot and wave styles.\n"
    L"Arrow settings have separate start marker, line style and end marker choices.\n"
    L"Pen can use tablet pressure. Laser has its own color and an adjustable idle delay.\n\n"
    L"Lasso: loop around ink; drag inside to move, corners to resize, top circle to rotate.\n"
    L"Selection buttons: Color, Save to library, Delete, rotate 90 degrees, Done.\n"
    L"Shapes > f(x): enter a formula and x range. Shift snaps lines/arrows to 15 degrees.\n"
    L"Line settings can magnetize endpoints to nearby lines and shape edges.\n"
    L"Pause for 3 seconds while keeping the pen on the screen to straighten a stroke.\n"
    L"Hold the Clear shortcut for 1 second WHILE drawing with Pen to straighten the current stroke.\n"
    L"Outside drawing, Clear still clears the page. Undo restores it.\n\n"
    L"Shapes contains f(x). The calculator includes a quadratic solver.\n"
    L"More contains shortcuts and exports. Single-key letters work in Penicillin.\n"
    L"Mouse keeps ink visible and lets you use the desktop. Board cycles white / dark / desktop.\n"
    L"Save keeps editable ink; Ink PNG exports transparent ink. Laser and selection handles are not exported.\n"
    L"Ctrl+Alt+Esc returns to Mouse. Primary monitor only. Enable Windows Ink in your pen driver.",
    L"Penicillin 1.6.0 | Quick guide",MB_OK|MB_TOPMOST);
}
static void Action(int id) {
  CancelShapesMenu();
  if (modal) {
    if (id == 0)
      SetTool(Tool::Mouse);
    return;
  }
  switch (id) {
  case 0:
  case 1:
  case 2:
  case 6:
  case 7:
  case 8:
  case 9:
  case 11:
  case 12:
  case 13:
  case 14:
    SetTool((Tool)id);
    break;
  case 3:
    EndDraw();
    laserStrokes.clear(); KillTimer(bar,11);
    ClearSelection(); doc.clear();
    Changed();
    status = L"Cleared | Undo restores all ink";
    break;
  case 4:
    EndDraw();
    ClearSelection();
    if(doc.undo() && historyContainsOpen) currentFile.clear();
    Changed();
    break;
  case 5:
    EndDraw();
    ClearSelection();
    if(doc.redo() && historyContainsOpen) currentFile.clear();
    Changed();
    break;
  case 20:
    ChangeWidth(-1);
    Settings(true);
    break;
  case 21:
    ChangeWidth(1);
    Settings(true);
    break;
  case 22:
    EndDraw(); if(PickColor()) RecolorSelected();
    break;
  case 23:
    favorites.back() = color;
    Settings(true);
    status = L"Color saved in last favorite slot";
    break;
  case 40: case 41: case 42: case 45: MathOrLibrary(id); break;
  case 43: EndDraw(); if(PickColor()) RecolorSelected(); break;
  case 44:
    EndDraw();
    if(!selected.empty()) {
      auto remaining=inkSelection::deleteSelection(doc.strokes,selected);
      ClearSelection(); if(doc.replace(std::move(remaining))) Changed();
    } break;
  case 46: EndDraw(); ClearSelection(); Render(); break;
  case 47: case 48: case 49:
    EndDraw();
    if(!selected.empty()) {
      const auto b=SelectionBounds();
      const float factor=id==48?1.1f:id==49?1.f/1.1f:1.f;
      auto transformed=inkSelection::transformSelection(doc.strokes,selected,
        {(b.left+b.right)*.5f,(b.top+b.bottom)*.5f},0,0,factor,id==47?1.57079632679f:0.f);
      if(doc.replace(std::move(transformed))) Changed();
      PositionSelectionBar();
    } break;
  case 50: ToolOptions(Tool::Pencil); break;
  case 51: ToolOptions(Tool::Highlighter); break;
  case 52: ToolOptions(Tool::Laser); break;
  case 53: ToolOptions(Tool::Line); break;
  case 54: ToolOptions(Tool::Arrow); break;
  case 55: ShapesOptions(); break;
  case 39:
    SaveFile(true);
    break;
  case 24:
    SaveFile();
    break;
  case 25:
    LoadFile();
    break;
  case 26:
    Export();
    break;
  case 34:
    EndDraw(); ClearSelection(); inkHidden=!inkHidden; tool=Tool::Mouse; ApplyOverlay();
    ReturnDrawingShortcutFocus();
    status=inkHidden ? L"Ink hidden | drawing preserved" : L"Ink visible | mouse is free";
    break;
  case 35:
    EndDraw(); boardMode=(boardMode+1)%3;
    if(tool==Tool::Mouse) SetTool(Tool::Pencil);
    Render(); status=boardMode==0 ? L"Desktop background" : boardMode==1 ? L"White board" : L"Dark board";
    break;
  case 36: Export(2); break;
  case 37: Export(1); break;
  case 38:
    EndDraw(); ShowWindow(overlay,SW_HIDE); modal=true;
    if(selectionBar) ShowWindow(selectionBar,SW_HIDE);
    shortcuts.showEditor(); modal=false; ApplyOverlay(); RefreshTooltips();
    FocusDrawingShortcuts();
    status=L"Shortcuts updated"; break;
  case 27:
    EndDraw(); Help();
    break;
  case 28:
    EndDraw();
    collapsed = !collapsed;
    ShowWindow(panel, SW_HIDE);
    SetWindowPos(bar, nullptr, 0, 0, Scale(STRIP_W), Scale(collapsed ? TAB_H : STRIP_H),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    SendMessageW(bar, WM_EXITSIZEMOVE, 0, 0);
    RefreshTooltips();
    Settings(true);
    break;
  case 30:
    EndDraw(); TogglePanel();
    break;
  case 31:
    ShowWindow(panel, SW_HIDE);
    break;
  case 29:
    PostMessageW(bar, WM_CLOSE, 0, 0);
    break;
  default:
    if (id >= 100 && id < 100 + (int)favorites.size()) {
      EndDraw();
      color = favorites[id - 100];
      Settings(true); RecolorSelected();
    }
  }
  RepaintUI();
}
static void Layout() {
  buttons.clear();
  auto add=[](int id,int x,int y,int w,int h,const wchar_t *label) {
    buttons.push_back({id,{x,y,x+w,y+h},label});
  };
  add(31,394,10,24,24,L"X");
  const int ids[]={1,11,2,13,6,12,7,9};
  const wchar_t* names[]={L"Pen",L"Highlight",L"Eraser",L"Laser",L"Line",L"Arrow",L"Circle",L"Rectangle"};
  for(int i=0;i<8;++i) add(ids[i],14+(i%4)*102,50+(i/4)*38,94,32,names[i]);
  add(20,14,136,32,30,L"-"); add(21,166,136,32,30,L"+");
  add(22,210,136,94,30,L"Color..."); add(23,312,136,102,30,L"Save color");
  for(int i=0;i<12;++i) add(100+i,15+i*33,184,27,27,L"");
  add(0,14,228,128,32,L"Mouse / visible");
  add(34,150,228,128,32,L"Show / hide ink");
  add(35,286,228,128,32,L"Board theme");
  add(24,14,274,94,32,L"Save"); add(39,116,274,94,32,L"Save as...");
  add(25,218,274,94,32,L"Open..."); add(3,320,274,94,32,L"Clear ink");
  add(26,14,314,128,32,L"Screen PNG"); add(37,150,314,128,32,L"Ink PNG");
  add(36,286,314,128,32,L"Copy image");
  add(14,14,354,94,32,L"Lasso"); add(55,116,354,94,32,L"Shapes...");
  add(41,218,354,94,32,L"Library..."); add(42,320,354,94,32,L"Calculator");
  add(50,14,394,128,30,L"Pen settings"); add(51,150,394,128,30,L"Highlight settings");
  add(52,286,394,128,30,L"Laser settings");
  add(38,14,438,264,36,L"Keyboard shortcuts..."); add(27,286,438,128,36,L"Quick guide");
}
static void PaintBar(HWND h) {
  PAINTSTRUCT ps;
  HDC target = BeginPaint(h, &ps);
  RECT pixels{};
  GetClientRect(h, &pixels);
  inkPaint::Paint(target,pixels,ps.rcPaint,[&](HDC dc) {
  LogicalDC(dc);
  RECT client=pixels;
  client.right=(client.right*96+(int)uiDpi-1)/(int)uiDpi;
  client.bottom=(client.bottom*96+(int)uiDpi-1)/(int)uiDpi;
  HBRUSH bg = CreateSolidBrush(RGB(248, 250, 252));
  FillRect(dc, &client, bg);
  DeleteObject(bg);
  SetBkMode(dc, TRANSPARENT);
  HFONT f =
      CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                  DEFAULT_PITCH, L"Segoe UI");
  auto old = SelectObject(dc, f);
  SetTextColor(dc, RGB(30, 41, 59));
  RECT title{38, 8, 310, 31};
  DrawTextW(dc, L"Tools & settings", -1, &title, DT_SINGLELINE | DT_VCENTER);
  HICON icon = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, Scale(22),
                                 Scale(22), LR_DEFAULTCOLOR);
  if (icon) {
    DrawIconEx(dc, 10, 8, icon, 22, 22, 0, nullptr, DI_NORMAL);
    DestroyIcon(icon);
  }
  for (auto &b : buttons) {

    COLORREF fill = RGB(237, 241, 246);
    bool active = b.id == (int)tool;
    if (b.id >= 100) {
      auto c = favorites[b.id - 100];
      fill = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
      active = c == color;
    } else if (active)
      fill = RGB(218, 242, 239);
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN p = CreatePen(PS_SOLID, active ? 2 : 1,
                       active ? RGB(18, 140, 128) : RGB(220, 226, 234));
    auto op = SelectObject(dc, p), ob = SelectObject(dc, brush);
    RoundRect(dc, b.r.left, b.r.top, b.r.right, b.r.bottom, 7, 7);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(p);
    DeleteObject(brush);
    SetTextColor(dc, RGB(38, 51, 69));
    bool disabled =
        (b.id == 4 && !doc.canUndo()) || (b.id == 5 && !doc.canRedo());
    if (disabled)
      SetTextColor(dc, RGB(122, 127, 143));
    RECT r = b.r;
    const wchar_t *label = b.label.c_str();
    if (b.id == 28 && collapsed)
      label = L"+";
    DrawTextW(dc, label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }
  {
    SetTextColor(dc, RGB(38, 51, 69));
    RECT r{48, 136, 164, 166};
    std::wstring width = L"Width: " + std::to_wstring((int)ActiveWidth()) + L" px";
    DrawTextW(dc, width.c_str(), -1, &r,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SetTextColor(dc, RGB(88, 105, 127));
    RECT st{14, 486, 414, 516};
    DrawTextW(dc, status.c_str(), -1, &st,
              DT_SINGLELINE | DT_END_ELLIPSIS | DT_VCENTER);
  }
  SelectObject(dc, old);
  DeleteObject(f);
  });
  EndPaint(h, &ps);
}
static LRESULT CALLBACK BarProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (modal &&
      (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK || m == WM_RBUTTONDOWN || m == WM_MOUSEWHEEL))
    return 0;
  if (h == panel && (m == WM_CLOSE || m == WM_DESTROY)) {
    if (m == WM_CLOSE)
      ShowWindow(panel, SW_HIDE);
    return 0;
  }
  switch (m) {
  case WM_PAINT:
    PaintBar(h);
    return 0;
  case WM_ERASEBKGND:
    return 1;
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_LBUTTONDBLCLK: {
    POINT p=UiPoint(l);
    for(const auto &b:buttons) if(PtInRect(&b.r,p) && HasToolSettings((Tool)b.id)) {
      if (inkSettings::isShapeTool((Tool)b.id)) ShapesOptions();
      else ToolOptions((Tool)b.id);
      return 0;
    }
    return 0;
  }
  case WM_LBUTTONDOWN: {
    POINT p=UiPoint(l);
    for (auto &b : buttons)
      if (PtInRect(&b.r, p)) {
        Action(b.id);
        return 0;
      }
    if (p.y < 40) {
      ReleaseCapture();
      SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
    return 0;
  }
  case WM_RBUTTONDOWN: {
    POINT p=UiPoint(l);
    for (auto &b : buttons)
      if (b.id >= 100 && PtInRect(&b.r, p)) {
        favorites[b.id - 100] = color;
        Settings(true);
        status = L"Favorite color updated";
        RepaintUI();
        return 0;
      }
    return 0;
  }
  case WM_MOUSEWHEEL:
    ChangeWidth(GET_WHEEL_DELTA_WPARAM(w)>0?1.f:-1.f);
    Settings(true);
    RepaintUI();
    return 0;
  case WM_HOTKEY:
    CancelShapesMenu();
    if (w == 10000)
      SetTool(Tool::Mouse);
    else if(w==3 && drawing && tool==Tool::Pencil) {
      if(!straightenWaiting && pending.tool == Tool::Pencil) {
        straightenWaiting=true; straightenStarted=GetTickCount64();
        straightenBinding={UINT(LOWORD(l)),UINT(HIWORD(l))};
        SetTimer(bar,12,20,nullptr);
      }
    } else Action((int)w);
    return 0;
  case WM_DPICHANGED:
    uiDpi=FittedDpi(HIWORD(w));
    SetWindowPos(bar,nullptr,0,0,Scale(STRIP_W),Scale(collapsed?TAB_H:STRIP_H),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    PositionPanel(); RefreshTooltips(); RepaintUI();
    return 0;
  case WM_TIMER:
    if (w == PenPauseTimer) UpdatePenPause(GetTickCount64());
    if(w==12) {
      const auto mods=straightenBinding.modifiers;
      const bool held=(GetAsyncKeyState((int)straightenBinding.key)&0x8000) &&
        (!(mods&MOD_CONTROL)||(GetAsyncKeyState(VK_CONTROL)&0x8000)) &&
        (!(mods&MOD_ALT)||(GetAsyncKeyState(VK_MENU)&0x8000)) &&
        (!(mods&MOD_SHIFT)||(GetAsyncKeyState(VK_SHIFT)&0x8000)) &&
        (!(mods&MOD_WIN)||((GetAsyncKeyState(VK_LWIN)|GetAsyncKeyState(VK_RWIN))&0x8000));
      UpdateStraightenHold(GetTickCount64(),held);
    }
    if(w==9) { KillTimer(h,9); if(toast) ShowWindow(toast,SW_HIDE); }
    if(w==11) { Render(); if(laserStrokes.empty()) KillTimer(h,11); }
    if (w == 8) {
      KillTimer(h, 8);
      renderQueued = false;
      Render();
    }
    if (w == 7) {
      KillTimer(h, 7);
      SaveRecovery();
    }
    return 0;
  case WM_DISPLAYCHANGE:
    sw = GetSystemMetrics(SM_CXSCREEN);
    sh = GetSystemMetrics(SM_CYSCREEN);
    uiDpi=FittedDpi(GetDpiForSystem());
    SetWindowPos(bar,nullptr,0,0,Scale(STRIP_W),Scale(collapsed?TAB_H:STRIP_H),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    RefreshTooltips();
    SetTool(Tool::Mouse);
    SetWindowPos(h, HWND_TOPMOST, 20, 20, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    return 0;
  case WM_QUERYENDSESSION:
    EndDraw();
    SaveRecovery();
    Settings(true);
    return TRUE;
  case WM_CLOSE:
    EndDraw();
    SaveRecovery();
    Settings(true);
    if (dirty &&
        GuardedBox(h, L"Automatic recovery could not be saved. Exit anyway?",
                   L"Penicillin", MB_YESNO | MB_ICONWARNING) != IDYES)
      return 0;
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    shortcuts.unregisterAll();
    UnregisterHotKey(h,10000);
    if(toast) DestroyWindow(toast);
    if(selectionBar) { DestroyWindow(selectionBar); selectionBar=nullptr; }
    DestroyWindow(overlay);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
// Compact primary toolbar. The full control panel is opened only on demand.
static void PositionPanel() {
  RECT r{}, work{};
  GetWindowRect(bar, &r);
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  int x = r.right + Scale(8);
  if (x + Scale(BW) > work.right)
    x = r.left - Scale(BW+8);
  x = std::clamp(x, (int)work.left,
                 std::max((int)work.left, (int)work.right - Scale(BW)));
  int y = std::clamp((int)r.top, (int)work.top,
                     std::max((int)work.top, (int)work.bottom - Scale(BH)));
  SetWindowPos(panel, HWND_TOPMOST, x, y, Scale(BW), Scale(BH), SWP_NOACTIVATE);
}
static void TogglePanel() {
  if (IsWindowVisible(panel)) {
    ShowWindow(panel, SW_HIDE);
    return;
  }
  PositionPanel();
  ShowWindow(panel, SW_SHOWNOACTIVATE);
  RepaintUI();
}
static void SlimLayout() {
  slimButtons.clear();
  const int ids[]={0,1,11,2,14,13,6,12,32,41,42,35,3,4,5,26,30};
  const wchar_t* tips[]={L"Mouse: keep ink visible",L"Pen",L"Highlighter",L"Whole-stroke eraser",
    L"Lasso: select and transform ink",L"Laser",L"Line",L"Arrow",L"Shapes and f(x) | double-click: settings",
    L"Saved shapes library",L"Scientific calculator",L"Board theme",L"Clear all ink",L"Undo",L"Redo",
    L"Screen PNG",L"More tools and settings"};
  static_assert(std::size(ids)==std::size(tips));
  for(int i=0;i<int(std::size(ids));++i) slimButtons.push_back({ids[i],
    {9,44+i*36,55,76+i*36},tips[i]});
  for(int i=0;i<12;++i) slimButtons.push_back({100+i,
    {10+(i%2)*24,672+(i/2)*22,30+(i%2)*24,692+(i/2)*22},L"Favorite color (right-click to replace)"});
  slimButtons.push_back({28,{9,842,55,872},L"Collapse toolbar"});
}
static void AddTooltips() {
  INITCOMMONCONTROLSEX init{sizeof(init), ICC_WIN95_CLASSES};
  InitCommonControlsEx(&init);
  tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                            WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                            CW_USEDEFAULT, bar, nullptr, instance, nullptr);
  SendMessageW(tooltip, TTM_SETMAXTIPWIDTH, 0, 260);
  RefreshTooltips();
}
static void RefreshTooltips() {
  if (!tooltip)
    return;
  SendMessageW(tooltip, TTM_POP, 0, 0);
  for (auto &b : slimButtons) {
    if(b.id<100 && b.id!=32 && b.id!=30 && b.id!=28) {
      auto label=shortcuts.labelFor(b.id), key=shortcuts.formatFor(b.id);
      if(!label.empty()) b.label=label+(key.empty()?L"":L" ("+key+L")");
      if(HasToolSettings((Tool)b.id)) b.label+=L" | double-click: settings";
    }
    TOOLINFOW ti{};
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_SUBCLASS;
    ti.hwnd = bar;
    ti.uId = b.id + 1;
    SendMessageW(tooltip, TTM_DELTOOLW, 0, (LPARAM)&ti);
    if (collapsed && b.id != 28)
      continue;
    ti.rect = collapsed ? RECT{9,44,55,74} : b.r;
    ti.rect={Scale(ti.rect.left),Scale(ti.rect.top),Scale(ti.rect.right),Scale(ti.rect.bottom)};
    ti.lpszText = collapsed ? const_cast<wchar_t *>(L"Expand toolbar")
                            : const_cast<wchar_t *>(b.label.c_str());
    SendMessageW(tooltip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
  }
}
static void DrawGlyph(HDC dc,int id,RECT r,bool active) {
  const bool disabled=(id==4&&!doc.canUndo())||(id==5&&!doc.canRedo());
  inkUI::DrawGlyph(dc,id,r,id==28?collapsed:active,color,disabled,uiDpi/96.f);
}
static RECT SlimRect(const Button &b) {
  return collapsed && b.id == 28 ? RECT{9,44,55,74} : b.r;
}
static void DrawSlimContent(HDC dc, const RECT &client) {
  HBRUSH bg = CreateSolidBrush(RGB(247, 250, 251));
  FillRect(dc, &client, bg);
  DeleteObject(bg);
  HPEN edge = CreatePen(PS_SOLID, 1, RGB(205, 210, 215));
  auto ep = SelectObject(dc, edge),
       eb = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, 0, 0, client.right, client.bottom, 12, 12);
  SelectObject(dc, ep);
  SelectObject(dc, eb);
  DeleteObject(edge);
  HICON icon = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, Scale(32),
                                 Scale(32), LR_DEFAULTCOLOR);
  if (icon) {
    DrawIconEx(dc, 16, 6, icon, 32, 32, 0, nullptr, DI_NORMAL);
    DestroyIcon(icon);
  }
  SetBkMode(dc,TRANSPARENT);
  auto text=[&](const wchar_t* value,RECT r,int size,int weight,COLORREF tint,UINT align=DT_LEFT) {
    HFONT font=CreateFontW(-size,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
      OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    auto old=SelectObject(dc,font); SetTextColor(dc,tint);
    DrawTextW(dc,value,-1,&r,align|DT_SINGLELINE|DT_VCENTER);
    SelectObject(dc,old); DeleteObject(font);
  };
  for (auto &b : slimButtons) {
    if (collapsed && b.id != 28)
      continue;
    RECT r = SlimRect(b);
    bool active = b.id == (int)tool || (b.id==35 && boardMode!=0) ||
      (b.id == 32 && (tool==Tool::Circle || tool==Tool::Square || tool==Tool::Rectangle));
    COLORREF fill = active ? RGB(211, 243, 235) : b.id==hoveredTool?RGB(230,242,242):RGB(255,255,255);
    if (b.id >= 100) {
      auto c = favorites[b.id - 100];
      fill = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
      active = c == color;
    }
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN p = CreatePen(PS_SOLID, active ? 2 : 1,
                       active ? RGB(20, 136, 148) : RGB(226, 229, 232));
    auto oldp = SelectObject(dc, p), oldb = SelectObject(dc, brush);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, b.id>=100?7:10, b.id>=100?7:10);
    SelectObject(dc, oldp);
    SelectObject(dc, oldb);
    DeleteObject(p);
    DeleteObject(brush);
    if (b.id < 100) {
      DrawGlyph(dc,b.id,r,active);
    }
  }
  if(!collapsed) {
    auto width=std::to_wstring((int)ActiveWidth())+L" px";
    text(width.c_str(),{6,810,58,834},12,FW_MEDIUM,RGB(69,99,109),DT_CENTER);
  }
}
static void PaintSlim(HWND h) {
  PAINTSTRUCT ps;
  HDC target=BeginPaint(h,&ps);
  RECT pixels{};
  GetClientRect(h,&pixels);
  inkPaint::Paint(target,pixels,ps.rcPaint,[&](HDC dc) {
    LogicalDC(dc);
    RECT logical{0,0,(pixels.right*96+(int)uiDpi-1)/(int)uiDpi,
                       (pixels.bottom*96+(int)uiDpi-1)/(int)uiDpi};
    DrawSlimContent(dc,logical);
  });
  EndPaint(h,&ps);
}
static void PopupMenuAt(HWND h, bool shapes) {
  HMENU menu = CreatePopupMenu();
  if (shapes) {
    AppendMenuW(menu, MF_STRING, 1007, L"Circle");
    AppendMenuW(menu, MF_STRING, 1008, L"Square");
    AppendMenuW(menu, MF_STRING, 1009, L"Rectangle");
    AppendMenuW(menu, MF_STRING, 1040, L"f(x)  Plot a function...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 1055, L"Shape and graph settings...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 1006, L"Line");
    AppendMenuW(menu, MF_STRING, 1012, L"Arrow");
  } else {
    AppendMenuW(menu,MF_STRING,1042,L"Scientific calculator...");
    AppendMenuW(menu,MF_STRING,1041,L"Saved shapes library...");
    AppendMenuW(menu,MF_STRING,1055,L"Shapes and f(x)...");
    AppendMenuW(menu,MF_STRING,1014,L"Lasso selection");
    AppendMenuW(menu,MF_STRING,1034,inkHidden?L"Show ink":L"Hide ink");
    AppendMenuW(menu,MF_STRING,1035,L"Cycle board: desktop / white / dark");
    AppendMenuW(menu,MF_STRING,1036,L"Copy image");
    AppendMenuW(menu,MF_STRING,1037,L"Save transparent ink PNG...");
    AppendMenuW(menu,MF_STRING,1038,L"Keyboard shortcuts...");
    AppendMenuW(menu, MF_STRING, 1030, L"Tools & settings...");
    AppendMenuW(menu, MF_STRING, 1024, L"Save drawing...");
    AppendMenuW(menu, MF_STRING, 1025, L"Open drawing...");
    AppendMenuW(menu, MF_STRING, 1027, L"Help / shortcuts");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 1028,
                collapsed ? L"Expand toolbar" : L"Collapse toolbar");
    AppendMenuW(menu, MF_STRING, 1029, L"Exit");
  }
  POINT p{};
  if (shapes) {
    for (const auto &button : slimButtons) if (button.id == 32) {
      p = {Scale(button.r.right + 8), Scale(button.r.top)};
      ClientToScreen(h, &p);
      break;
    }
  } else GetCursorPos(&p);
  SetForegroundWindow(h);
  bool old = modal;
  modal = true;
  int command =
      TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x,
                     p.y, 0, h, nullptr);
  modal = old;
  DestroyMenu(menu);
  if (command)
    Action(command - 1000);
}
static LRESULT CALLBACK SlimProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_TIMER && w == ShapesMenuTimer) {
    if (shapesMenuPending) {
      CancelShapesMenu();
      if (!collapsed && !modal && !drawing) PopupMenuAt(h, true);
    }
    return 0;
  }
  if (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK || m == WM_RBUTTONDOWN ||
      m == WM_CANCELMODE || m == WM_CLOSE) CancelShapesMenu();
  if (modal && (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK ||
                m == WM_RBUTTONDOWN || m == WM_MOUSEWHEEL))
    return 0;
  switch (m) {
  case WM_PAINT:
    PaintSlim(h);
    return 0;
  case WM_MOUSEMOVE: {
    const POINT p=UiPoint(l); int hovered=-1;
    for(const auto &b:slimButtons) {
      const RECT r=SlimRect(b);
      if((!collapsed||b.id==28) && PtInRect(&r,p)) { hovered=b.id; break; }
    }
    if(hoveredTool!=hovered) { hoveredTool=hovered; InvalidateRect(h,nullptr,FALSE); }
    TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,h,0}; TrackMouseEvent(&track);
    return 0;
  }
  case WM_MOUSELEAVE:
    hoveredTool=-1; InvalidateRect(h,nullptr,FALSE); return 0;
  case WM_SIZE: {
    HRGN r = CreateRoundRectRgn(0, 0, LOWORD(l) + 1, HIWORD(l) + 1, 12, 12);
    if (!SetWindowRgn(h, r, TRUE))
      DeleteObject(r);
    return 0;
  }
  case WM_LBUTTONDBLCLK: {
    const POINT p=UiPoint(l);
    if(p.y<40) Action(28);
    else if(!collapsed) for(const auto &b:slimButtons) {
      if (!PtInRect(&b.r,p)) continue;
      if (b.id == 32) ShapesOptions();
      else if (HasToolSettings((Tool)b.id)) ToolOptions((Tool)b.id);
      break;
    }
    return 0;
  }
  case WM_LBUTTONDOWN: {
    POINT p=UiPoint(l);
    for (auto &b : slimButtons)
      if ((!collapsed || b.id == 28)) {
        RECT r = SlimRect(b);
        if (PtInRect(&r, p)) {
          if (b.id == 32) {
            // Opening a modal menu on button-down would swallow the double-click.
            shapesMenuPending = SetTimer(h, ShapesMenuTimer, GetDoubleClickTime(), nullptr) != 0;
            if (!shapesMenuPending) PopupMenuAt(h, true);
          } else
            Action(b.id);
          return 0;
        }
      }
    if (p.y < 40) {
      ReleaseCapture();
      SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
      PositionPanel();
    }
    return 0;
  }
  case WM_RBUTTONDOWN: {
    POINT p=UiPoint(l);
    if (!collapsed)
      for (auto &b : slimButtons)
        if (b.id >= 100 && PtInRect(&b.r, p)) {
          favorites[b.id - 100] = color;
          Settings(true);
          RepaintUI();
          return 0;
        }
    PopupMenuAt(h, false);
    return 0;
  }
  case WM_EXITSIZEMOVE: {
    RECT r{}, work{};
    GetWindowRect(h, &r);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = std::clamp((int)r.left, (int)work.left,
                       std::max((int)work.left, (int)work.right - Scale(STRIP_W)));
    int y =
        std::clamp((int)r.top, (int)work.top,
                   std::max((int)work.top,
                            (int)work.bottom - Scale(collapsed ? TAB_H : STRIP_H)));
    SetWindowPos(h, nullptr, x, y, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    PositionPanel();
    Settings(true);
    return 0;
  }
  case WM_MOUSEWHEEL:
    ChangeWidth(GET_WHEEL_DELTA_WPARAM(w)>0?1.f:-1.f);
    Settings(true);
    RepaintUI();
    return 0;
  }
  return BarProc(h, m, w, l);
}
static bool PenMouse() {
  return (GetMessageExtraInfo() & 0xFFFFFF00) == 0xFF515700 &&
         (penActive ||
          (lastPenEvent != 0 && GetTickCount64() - lastPenEvent < 120));
}
static float PenPressure(const POINTER_PEN_INFO &info) {
  if(tool!=Tool::Pencil || !toolPreferences.pen.pressure || !(info.penMask&PEN_MASK_PRESSURE)) return 1.f;
  return .15f+.85f*std::sqrt(std::clamp(info.pressure/1024.f,0.f,1.f));
}
static LRESULT CALLBACK OverlayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_SETCURSOR:
    if (LOWORD(l) != HTCLIENT)
      return DefWindowProcW(h, m, w, l);
    SetCursor(modal ? LoadCursorW(nullptr, IDC_ARROW)
                    : cursorCache.get(tool, h, CursorColor()));
    return TRUE;
  case WM_POINTERDOWN:
  case WM_POINTERUPDATE:
  case WM_POINTERUP: {
    UINT32 id = GET_POINTERID_WPARAM(w);
    POINTER_PEN_INFO info{};
    if (!GetPointerPenInfo(id, &info))
      break;
    if (!modal)
      SetCursor(cursorCache.get(tool, h, CursorColor()));
    ink::Point p{(float)info.pointerInfo.ptPixelLocation.x,
                 (float)info.pointerInfo.ptPixelLocation.y,PenPressure(info)};
    if (info.pointerInfo.pointerFlags & POINTER_FLAG_CANCELED) {
      EndDraw(false);
      return 0;
    }
    if (m == WM_POINTERDOWN) {
      if (modal || drawing)
        return 0;
      lastPenEvent = GetTickCount64();
      penActive = true;
      penId = id;
      BeginDraw(p);
    } else if (penActive && id == penId) {
      lastPenEvent = GetTickCount64();
      UINT32 count=0;
      if(GetPointerPenInfoHistory(id,&count,nullptr) && count>0 && count<=4096) {
        std::vector<POINTER_PEN_INFO> history(count);
        if(GetPointerPenInfoHistory(id,&count,history.data())) {
          RECT device{},display{};
          const bool mapped=GetPointerDeviceRects(info.pointerInfo.sourceDevice,&device,&display) &&
            device.right!=device.left && device.bottom!=device.top;
          for(UINT32 i=std::min<UINT32>(count,(UINT32)history.size());i>0;--i) {
            const auto &sample=history[i-1].pointerInfo;
            if(!(sample.pointerFlags&POINTER_FLAG_INCONTACT) && m!=WM_POINTERUP) continue;
            ink::Point q{(float)sample.ptPixelLocation.x,(float)sample.ptPixelLocation.y,PenPressure(history[i-1])};
            if(mapped) {
              q.x=display.left+static_cast<float>((double(sample.ptHimetricLocation.x)-device.left)*(display.right-display.left)/(device.right-device.left));
              q.y=display.top+static_cast<float>((double(sample.ptHimetricLocation.y)-device.top)*(display.bottom-display.top)/(device.bottom-device.top));
            }
            MoveDraw(q);
          }
        } else MoveDraw(p);
      } else MoveDraw(p);
      if (m == WM_POINTERUP)
        EndDraw();
    }
    return 0;
  }
  case WM_LBUTTONDOWN:
    if (!PenMouse() && !penActive)
      BeginDraw({(float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)});
    return 0;
  case WM_MOUSEMOVE:
    if (!PenMouse() && !penActive)
      MoveDraw({(float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)});
    return 0;
  case WM_LBUTTONUP:
    if (!PenMouse() && !penActive) {
      MoveDraw({(float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)});
      EndDraw();
    }
    return 0;
  case WM_POINTERCAPTURECHANGED:
    if (penActive)
      EndDraw();
    return 0;
  case WM_CAPTURECHANGED:
    if (drawing && ((HWND)l) != h)
      EndDraw();
    return 0;
  case WM_CANCELMODE:
    EndDraw();
    return 0;
  case WM_KEYDOWN:
    if (w == VK_ESCAPE)
      SetTool(Tool::Mouse);
    return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int) {
  instance = hi;
  // Explicit profiles let development/QA run beside a user's normal session.
  std::wstring requestedProfile;
  bool noHotkeys=false, explicitProfile=false, invalidProfile=false;
  int argumentCount=0;
  LPWSTR* arguments=CommandLineToArgvW(GetCommandLineW(),&argumentCount);
  for(int i=1;arguments && i<argumentCount;++i) {
    if(wcscmp(arguments[i],L"--profile")==0) {
      explicitProfile=true;
      if(i+1<argumentCount && arguments[i+1][0] && wcsncmp(arguments[i+1],L"--",2)!=0)
        requestedProfile=arguments[++i];
      else invalidProfile=true;
    }
    else if(wcscmp(arguments[i],L"--no-hotkeys")==0) noHotkeys=true;
  }
  if(arguments) LocalFree(arguments);
  if(explicitProfile && !invalidProfile) {
    wchar_t absolute[32768]{};
    const DWORD count=GetFullPathNameW(requestedProfile.c_str(),32768,absolute,nullptr);
    if(count>0 && count<32768) requestedProfile=absolute;
    else invalidProfile=true;
  }
  if(invalidProfile) {
    GuardedBox(nullptr,L"--profile requires a valid, nonempty folder path.",L"Penicillin",MB_OK|MB_ICONWARNING);
    return 4;
  }
  PWSTR local=nullptr;
  if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local))) {
    GuardedBox(nullptr,L"Penicillin could not locate Local AppData. The app will close without changing your data.",
               L"Penicillin",MB_OK|MB_ICONWARNING);
    return 4;
  }
  const std::wstring localDirectory=local;
  CoTaskMemFree(local);
  if(explicitProfile && penicillinProfile::IsDefaultDirectory(requestedProfile,localDirectory)) {
    GuardedBox(nullptr,L"--profile cannot select Penicillin's default folder or the earlier version's default folder. "
                       L"Launch normally to use or migrate the default profile, or choose a separate folder for --profile.",
               L"Penicillin",MB_OK|MB_ICONWARNING);
    return 4;
  }
  const auto mutexNames=explicitProfile?penicillinProfile::ExplicitLocks(requestedProfile):
    penicillinProfile::DefaultLocks(localDirectory);
  penicillinProfile::InstanceLock instanceLock;
  const auto lock=instanceLock.acquire(mutexNames);
  if (lock == penicillinProfile::LockResult::AlreadyRunning) {
    GuardedBox(nullptr,
               L"Penicillin or a compatible earlier version is already running. "
               L"Use Ctrl+Alt+1 to draw or Ctrl+Alt+0 for normal mouse. "
               L"Close the running app before switching versions.",
               L"Penicillin", MB_OK);
    return 0;
  }
  if(lock != penicillinProfile::LockResult::Acquired) {
    GuardedBox(nullptr,L"Penicillin could not secure its profile. The app will close without changing your data.",
               L"Penicillin",MB_OK|MB_ICONWARNING);
    return 4;
  }
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  std::wstring legacyDirectory;
  if(explicitProfile) dataDir=requestedProfile;
  else {
    dataDir=localDirectory+L"\\Penicillin";
    legacyDirectory=localDirectory+L"\\"+penicillinProfile::LegacyDirectory;
  }
  const auto profile=penicillinProfile::Prepare(dataDir,legacyDirectory,!explicitProfile);
  if(!profile) {
    std::wstring message=L"Penicillin could not prepare its profile (Windows error "+
      std::to_wstring(profile.error)+L"). The app will close. Existing profile data was not overwritten. "
      L"If this was a migration, the original profile is unchanged; retry after resolving the file or disk problem.";
    if(!profile.leftover.empty()) message+=L"\n\nAn unfinished staging folder remains at:\n"+profile.leftover;
    GuardedBox(nullptr,message.c_str(),L"Penicillin",MB_OK|MB_ICONWARNING);
    return 4;
  }
  GdiplusStartupInput input;
  if (GdiplusStartup(&gdip, &input, nullptr) != Ok) return 1;
  uiDpi=FittedDpi(GetDpiForSystem());
  if(!uiDpi) uiDpi=96;
  Settings(false);
  std::string recovery;
  bool recoveryBad = false;
  if (GetFileAttributesW(Path(L"recovery.bzink").c_str()) !=
      INVALID_FILE_ATTRIBUTES) {
    if (ReadText(Path(L"recovery.bzink"), recovery) && doc.load(recovery))
      doc.resetHistory();
    else {
      recoveryBad = true;
      std::wstring backup = Path(L"recovery-unreadable-") +
                            std::to_wstring(GetTickCount64()) + L".bzink";
      if (!CopyFileW(Path(L"recovery.bzink").c_str(), backup.c_str(), TRUE)) {
        GuardedBox(
            nullptr,
            L"The previous recovery file cannot be read or backed up. To avoid "
            L"overwriting it, the app will close. Please copy your Penicillin "
            L"profile folder to a safe location before restarting.",
            L"Penicillin", MB_OK | MB_ICONWARNING);
        GdiplusShutdown(gdip);
        return 3;
      }
    }
  }
  sw = GetSystemMetrics(SM_CXSCREEN);
  sh = GetSystemMetrics(SM_CYSCREEN);
  WNDCLASSW wc{};
  wc.hInstance = hi;
  wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.lpfnWndProc = OverlayProc;
  wc.lpszClassName = L"Penicillin.Overlay";
  RegisterClassW(&wc);
  wc.lpfnWndProc = BarProc;
  wc.style=CS_DBLCLKS;
  wc.lpszClassName = L"Penicillin.Panel";
  RegisterClassW(&wc);
  wc.lpfnWndProc = SlimProc;
  wc.lpszClassName = L"Penicillin.Toolbar";
  wc.style = CS_DROPSHADOW | CS_DBLCLKS;
  RegisterClassW(&wc);
  overlay = CreateWindowExW(
      WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
      L"Penicillin.Overlay", L"Penicillin drawing overlay", WS_POPUP, 0, 0, sw, sh,
      nullptr, nullptr, hi, nullptr);
  Layout();
  bar = CreateWindowExW(WS_EX_TOPMOST | WS_EX_APPWINDOW, L"Penicillin.Toolbar",
                        L"Penicillin", WS_POPUP, savedX, savedY, Scale(STRIP_W), Scale(collapsed?TAB_H:STRIP_H),
                        nullptr, nullptr, hi, nullptr);
  panel = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"Penicillin.Panel",
                          L"Penicillin | Tools & colors", WS_POPUP, 80, 20,
                          Scale(BW), Scale(BH), bar, nullptr, hi, nullptr);
  SlimLayout();
  AddTooltips();
  if (!bar || !overlay || !panel) {
    GdiplusShutdown(gdip);
    return 2;
  }
  const UINT ca=MOD_CONTROL|MOD_ALT;
  std::vector<inkKeys::ActionSpec> specs={
    {0,L"Mouse / visible ink",ca,'0'},{1,L"Pen",ca,'1'},{2,L"Whole-stroke eraser",ca,'2'},
    {3,L"Clear ink",ca,'3'},{4,L"Undo",ca,'4'},{5,L"Redo",ca,'5'},
    {6,L"Line",ca,'6'},{7,L"Circle",ca,'7'},{8,L"Square",ca,'8'},{9,L"Rectangle",ca,'9'},
    {11,L"Highlighter",0,0},{12,L"Arrow",0,0},{13,L"Laser",0,0},
    {14,L"Lasso selection",0,0},{40,L"Plot f(x)",0,0},{41,L"Saved shapes library",0,0},{42,L"Scientific calculator",0,0},
    {43,L"Recolor selection",0,0},{44,L"Delete selection",0,0},{45,L"Save selection to library",0,0},
    {46,L"Deselect",0,0},{47,L"Rotate selection 90 degrees",0,0},{48,L"Enlarge selection",0,0},{49,L"Shrink selection",0,0},
    {50,L"Pen settings",0,0},{51,L"Highlighter settings",0,0},{52,L"Laser settings",0,0},
    {53,L"Line settings",0,0},{54,L"Arrow settings",0,0},{55,L"Shape and graph settings",0,0},
    {24,L"Save",0,0},{39,L"Save as",0,0},{25,L"Open",0,0},{26,L"Screen PNG",0,0},
    {34,L"Show / hide ink",0,0},{35,L"Cycle board background",0,0},{36,L"Copy image",0,0},
    {37,L"Transparent ink PNG",0,0},{38,L"Edit keyboard shortcuts",0,0},
    {28,L"Collapse / expand toolbar",0,0},{30,L"More tools",0,0},{22,L"Color picker",0,0},
    {20,L"Thinner active tool",0,0},{21,L"Thicker active tool",0,0},{27,L"Quick guide",0,0}};
  if(!noHotkeys) {
    shortcuts.initialize(bar,Path(L"shortcuts.txt"),specs);
    RegisterHotKey(bar,10000,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,VK_ESCAPE);
  }
  RefreshTooltips();
  SendMessageW(bar,WM_EXITSIZEMOVE,0,0);
  ShowWindow(bar,SW_SHOWNOACTIVATE);
  ApplyOverlay();
  if(recoveryBad) Error(L"An unreadable recovery was backed up. Your manually saved files are unchanged.");

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    const bool inDrawingUI = !modal && IsShortcutWindow(msg.hwnd) &&
                             (msg.hwnd != overlay || tool != Tool::Mouse);
    if (shortcuts.translateLocal(msg, inDrawingUI)) continue;
    if (inDrawingUI && msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
      CancelShapesMenu();
      SetTool(Tool::Mouse);
      continue;
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  cursorCache.clear();
  FreeCanvas();
  GdiplusShutdown(gdip);
  return 0;
}
