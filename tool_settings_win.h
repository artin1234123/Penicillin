#ifndef PENICILLIN_TOOL_SETTINGS_WIN_H
#define PENICILLIN_TOOL_SETTINGS_WIN_H
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <objidl.h>
#include <gdiplus.h>
#include "tool_settings.h"
#include "ui_theme.h"
#include "ink_render.h"

// Shared native modal scaffolding. Callers suspend drawing before opening it.
namespace inkDialog {
class Modal {
public:
  HWND window = nullptr, owner = nullptr;
  HINSTANCE instance = nullptr;
  UINT dpi = 96;
  HFONT font = nullptr;
  bool accepted = false;
  virtual ~Modal() {
    if (window) DestroyWindow(window);
    if (font) DeleteObject(font);
  }
  int scale(int value) const { return MulDiv(value, static_cast<int>(dpi), 96); }
  HWND control(const wchar_t *kind, const wchar_t *text, DWORD style,
               int x, int y, int width, int height, int id) {
    if (wcscmp(kind,L"BUTTON") == 0 && (style & BS_TYPEMASK) <= BS_DEFPUSHBUTTON)
      style = (style & ~BS_TYPEMASK) | BS_OWNERDRAW;
    if (wcscmp(kind,L"EDIT") == 0) style |= WS_BORDER;
    HWND child = CreateWindowExW(0,
        kind, text, WS_CHILD | WS_VISIBLE | style, scale(x), scale(y), scale(width), scale(height),
        window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return child;
  }
  void report(const wchar_t *text) {
    MessageBoxW(window, text, L"Penicillin", MB_OK | MB_ICONINFORMATION);
  }
  void finish(bool ok) { accepted = ok; if (window) DestroyWindow(window); }
  HWND createWindow(HWND parent,HINSTANCE app,UINT requested,const wchar_t *title,int width,int height) {
    if(window) return nullptr;
    owner = parent; instance = app; dpi = requested ? requested : 96;
    INITCOMMONCONTROLSEX common{sizeof(common), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&common);
    RECT work{};
    MONITORINFO monitor{}; monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor)) work = monitor.rcWork;
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int fit = std::min(MulDiv(work.right - work.left - 24, 96, width + 20),
                             MulDiv(work.bottom - work.top - 24, 96, height + 50));
    dpi = std::min(dpi, static_cast<UINT>(std::max(48, fit)));
    font = inkTheme::makeFont(dpi);
    WNDCLASSW wc{}; wc.hInstance = instance; wc.lpfnWndProc = procedure;
    wc.lpszClassName = L"Penicillin.NativeModal.v15"; wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = inkTheme::backgroundBrush();
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    const DWORD extended = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT | WS_EX_TOPMOST;
    RECT outer{0, 0, scale(width), scale(height)};
    AdjustWindowRectEx(&outer, style, FALSE, extended);
    const int actualW = outer.right - outer.left, actualH = outer.bottom - outer.top;
    HWND created = CreateWindowExW(extended, wc.lpszClassName, title, style,
        work.left + std::max(0, (static_cast<int>(work.right - work.left) - actualW) / 2),
        work.top + std::max(0, (static_cast<int>(work.bottom - work.top) - actualH) / 2),
        actualW, actualH, owner, nullptr, instance, this);
    return created;
  }
  bool run(HWND parent,HINSTANCE app,UINT requested,const wchar_t *title,int width,int height) {
    HWND created=createWindow(parent,app,requested,title,width,height);
    if (!created) return false;
    const bool ownerEnabled = owner && IsWindowEnabled(owner);
    if (ownerEnabled) EnableWindow(owner, FALSE);
    ShowWindow(created, SW_SHOW); SetForegroundWindow(created);
    HWND first = GetNextDlgTabItem(created, nullptr, FALSE);
    if (first) SetFocus(first);
    MSG message{}; bool quit = false; int quitCode = 0;
    while (window) {
      const BOOL result = GetMessageW(&message, nullptr, 0, 0);
      if (result <= 0) {
        quit = result == 0; quitCode = static_cast<int>(message.wParam);
        if (window) DestroyWindow(window);
        break;
      }
      if (!IsDialogMessageW(created, &message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    if (ownerEnabled && IsWindow(owner)) EnableWindow(owner, TRUE);
    if (IsWindow(owner)) SetForegroundWindow(owner);
    if (quit) PostQuitMessage(quitCode);
    return accepted && !quit;
  }
protected:
  virtual void build() = 0;
  virtual LRESULT handle(UINT message, WPARAM w, LPARAM l) {
    if (message == WM_DRAWITEM) {
      const auto &item=*reinterpret_cast<DRAWITEMSTRUCT *>(l);
      if (item.CtlType == ODT_BUTTON) { inkTheme::drawButton(item,dpi,item.CtlID==IDOK); return TRUE; }
    }
    if (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX)
      return inkTheme::controlColors(message,w);
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(w) == IDCANCEL)) { finish(false); return 0; }
    return DefWindowProcW(window, message, w, l);
  }
private:
  static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    auto self = reinterpret_cast<Modal *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
      self = static_cast<Modal *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
      self->window = hwnd;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self) return DefWindowProcW(hwnd, message, w, l);
    if (message == WM_CREATE) { self->build(); return 0; }
    if (message == WM_NCDESTROY) {
      self->window = nullptr; SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
      return DefWindowProcW(hwnd, message, w, l);
    }
    return self->handle(message, w, l);
  }
};
} // namespace inkDialog

namespace inkSettings {
inline const wchar_t *toolTitle(ink::Tool tool) {
  switch (tool) {
  case ink::Tool::Highlighter: return L"Highlighter";
  case ink::Tool::Laser: return L"Laser";
  case ink::Tool::Line: return L"Line";
  case ink::Tool::Arrow: return L"Arrow";
  case ink::Tool::Circle: case ink::Tool::Square: case ink::Tool::Rectangle: return L"Shapes";
  default: return L"Pen";
  }
}
inline const wchar_t *patternName(int index) {
  static const wchar_t *names[]={L"Solid",L"Dashed",L"Dotted",L"Dash + dot",L"Long dash",L"Dash + two dots",L"Wave"};
  return index>=0 && index<7 ? names[index] : L"";
}
inline const wchar_t *markerName(int index) {
  static const wchar_t *names[]={L"Default",L"None",L"Triangle",L"Reverse triangle",L"Arrow",L"Reverse arrow",
    L"Open arrow",L"Reverse open",L"Slash",L"Bar",L"Backslash",L"Square",L"Circle"};
  return index>=0 && index<13 ? names[index] : L"";
}
inline void DrawToolPreview(Gdiplus::Graphics &g, const ToolSettings &settings, ink::Tool tool,
                            unsigned sharedColor, Gdiplus::RectF rect, bool lineSnap = false) {
  const auto saved=g.Save(); g.SetClip(rect);
  const float s=rect.Width/500.f;
  ink::Stroke stroke{tool,withOpacity(tool==ink::Tool::Laser ? settings.color : sharedColor,settings.opacity),
                     settings.width*s,{},settings.style};
  auto point=[&](float x,float y,float pressure=1.f) {
    return ink::Point{rect.X+x*rect.Width,rect.Y+y*rect.Height,
                      settings.pressure && tool==ink::Tool::Pencil ? pressure : 1.f};
  };
  if (tool==ink::Tool::Line || tool==ink::Tool::Arrow)
    stroke.points={point(.12f,.53f),point(.88f,.53f)};
  else stroke.points={point(.10f,.60f,.25f),point(.17f,.39f,.4f),point(.25f,.67f,.65f),
    point(.34f,.38f,.95f),point(.43f,.66f,1.f),point(.53f,.37f,.8f),point(.63f,.64f,.55f),
    point(.73f,.40f,.3f),point(.90f,.55f,.18f)};
  if (tool == ink::Tool::Line && lineSnap) {
    const auto contact = point(.79f, .53f);
    const float radius = rect.Height * .32f;
    stroke.points.back() = contact;
    Gdiplus::Pen outline(inkTheme::color(inkTheme::muted), 2.f * s);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.DrawEllipse(&outline, contact.x, contact.y - radius, 2 * radius, 2 * radius);
    inkRender::DrawStroke(g, stroke);
    Gdiplus::Pen marker(inkTheme::color(inkTheme::accent), 2.f * s);
    g.DrawEllipse(&marker, contact.x - 6*s, contact.y - 6*s, 12*s, 12*s);
  } else {
    inkRender::DrawStroke(g, stroke);
  }
  g.Restore(saved);
}
inline const wchar_t *shapeName(Shape shape) {
  switch(shape) {
  case Shape::Square: return L"Square";
  case Shape::Rectangle: return L"Rectangle";
  case Shape::Graph: return L"f(x)";
  default: return L"Circle";
  }
}
inline void DrawShapePreview(Gdiplus::Graphics &g,const ToolSettings &settings,Shape shape,
                             unsigned sharedColor,Gdiplus::RectF rect) {
  const auto saved=g.Save(); g.SetClip(rect);
  const ink::Tool tool=shape==Shape::Graph ? ink::Tool::Polyline : shape==Shape::Rectangle ? ink::Tool::Rectangle :
                       shape==Shape::Square ? ink::Tool::Square : ink::Tool::Circle;
  // Fit the whole outline in the preview, including wave crests on wide strokes.
  const bool wave = settings.style.pattern == ink::LinePattern::Wave;
  const float maximumWidth = rect.Height * (wave ? .16f : .4f);
  const float scale = rect.Width / 500.f;
  const float width = settings.width <= 5.f ? settings.width * scale
      : 5.f * scale + (maximumWidth - 5.f * scale) * (settings.width - 5.f) / 75.f;
  ink::Stroke stroke{tool,withOpacity(sharedColor,settings.opacity),width,{},settings.style};
  if(shape==Shape::Graph) {
    for(int i=0;i<=40;++i) {
      const float x=-1.f+i/20.f;
      stroke.points.push_back({rect.X+rect.Width*(.5f+.38f*x),rect.Y+rect.Height*(.75f-.5f*x*x)});
    }
  } else {
    const float inset = width*.5f + (wave ? std::max(2.f,width*.75f) : 0.f);
    const float h=std::min(rect.Height*.78f,rect.Height-2*inset-4.f);
    const float w=shape==Shape::Rectangle ? rect.Width*.4f : h;
    stroke.points={{rect.X+(rect.Width-w)*.5f,rect.Y+(rect.Height-h)*.5f},
                   {rect.X+(rect.Width+w)*.5f,rect.Y+(rect.Height+h)*.5f}};
  }
  inkRender::DrawStroke(g,stroke); g.Restore(saved);
}

class ToolEditor final : public inkDialog::Modal {
public:
  ToolEditor(ink::Tool selected,ToolSettings settings,unsigned color=0xFFFF4665)
      : value(settings),tool(selected),sharedColor(color) {}
  ToolSettings value;
  bool lineSnap = false;
  float laserIdleSeconds = 2;
  Shape shape = Shape::Circle;
  int dialogHeight() const { return tool==ink::Tool::Pencil ? 660 : tool==ink::Tool::Arrow ? 636 :
                                   isShapeTool(tool) ? 678 : tool==ink::Tool::Line ? 646 :
                                   tool==ink::Tool::Laser ? 654 : 566; }
private:
  ink::Tool tool;
  unsigned sharedColor;
  bool syncing=false;
  unsigned editedFields=0;
  enum : int { widthSlider=410,widthEdit,opacitySlider,opacityEdit,pressureCheck,colorButton,
               roundButton,flatButton,angleSlider,angleEdit,patternCombo,startCombo,endCombo,
               snapButton,idleSlider,idleEdit,shapeCircle,shapeSquare,shapeRectangle,shapeGraph };
  int optionHeight() const { return dialogHeight()-480; }
  float unit() const { return dpi/96.f; }
  Gdiplus::RectF rect(float x,float y,float w,float h) const { const float s=unit(); return {x*s,y*s,w*s,h*s}; }
  void refresh() {
    if (!window) return;
    InvalidateRect(window,nullptr,FALSE);
    for (int id : {roundButton,flatButton,pressureCheck,snapButton,shapeCircle,shapeSquare,shapeRectangle,shapeGraph}) {
      HWND child=GetDlgItem(window,id); if(child) InvalidateRect(child,nullptr,FALSE);
    }
  }
  static std::wstring number(float value) {
    std::wostringstream out; out.imbue(std::locale::classic()); out<<std::fixed<<std::setprecision(2)<<value;
    auto text=out.str(); while(!text.empty() && text.back()==L'0') text.pop_back();
    if(!text.empty() && text.back()==L'.') text.pop_back(); return text;
  }
  bool readNumber(int id,float minimum,float maximum,float &result) const {
    wchar_t text[32]{}; GetDlgItemTextW(window,id,text,32);
    std::wistringstream in(text); in.imbue(std::locale::classic()); float next=0;
    if(!(in>>next) || !std::isfinite(next) || next<minimum || next>maximum) return false;
    in>>std::ws; if(!in.eof()) return false; result=next; return true;
  }
  void setNumber(int id,float numberValue) { SetDlgItemTextW(window,id,number(numberValue).c_str()); }
  void slider(int id,int edit,int y,int minimum,int maximum,float position) {
    HWND track=control(TRACKBAR_CLASSW,L"",WS_TABSTOP|TBS_NOTICKS,36,y,420,32,id);
    SendMessageW(track,TBM_SETRANGE,TRUE,MAKELPARAM(minimum,maximum));
    SendMessageW(track,TBM_SETPOS,TRUE,static_cast<LPARAM>(std::lround(position)));
    control(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL|ES_CENTER,472,y+1,68,28,edit);
    SendDlgItemMessageW(window,edit,EM_SETLIMITTEXT,12,0); setNumber(edit,position);
  }
  void combo(int id,int x,int y,int width,bool pattern,int selected) {
    HWND list=control(L"COMBOBOX",L"",WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS,
                      x,y,width,410,id);
    const int count=pattern ? 7 : 13;
    for(int i=0;i<count;++i) SendMessageW(list,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(pattern ? patternName(i) : markerName(i)));
    SendMessageW(list,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),scale(38));
    SendMessageW(list,CB_SETITEMHEIGHT,0,scale(32));
    SendMessageW(list,CB_SETDROPPEDWIDTH,scale(std::max(width,250)),0);
    SendMessageW(list,CB_SETCURSEL,selected,0);
    SetWindowSubclass(list,comboProcedure,1,reinterpret_cast<DWORD_PTR>(this));
  }
  void paintCombo(HWND child,HDC dc) {
    using namespace Gdiplus;
    RECT client{}; GetClientRect(child,&client);
    {
      Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias);
      SolidBrush canvas(inkTheme::color(inkTheme::surface)); g.FillRectangle(&canvas,0,0,client.right,client.bottom);
      inkTheme::roundedRect(g,RectF(unit(),unit(),client.right-2*unit(),client.bottom-2*unit()),inkTheme::surface,
                             7*unit(),GetFocus()==child ? inkTheme::accent : inkTheme::border,unit());
    }
    DRAWITEMSTRUCT item{}; item.CtlType=ODT_COMBOBOX; item.CtlID=GetDlgCtrlID(child);
    item.itemID=static_cast<UINT>(SendMessageW(child,CB_GETCURSEL,0,0)); item.itemAction=ODA_DRAWENTIRE;
    item.hwndItem=child; item.hDC=dc; item.rcItem={scale(4),scale(3),client.right-scale(25),client.bottom-scale(3)};
    drawCombo(item);
    const float x=client.right-14*unit(),y=client.bottom*.5f;
    Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen chevron(inkTheme::color(inkTheme::muted),1.5f*unit());
    g.DrawLine(&chevron,x-4*unit(),y-2*unit(),x,y+2*unit());
    g.DrawLine(&chevron,x,y+2*unit(),x+4*unit(),y-2*unit());
  }
  static LRESULT CALLBACK comboProcedure(HWND child,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data) {
    auto self=reinterpret_cast<ToolEditor *>(data);
    if(message==WM_PAINT) { PAINTSTRUCT ps{}; HDC dc=BeginPaint(child,&ps); self->paintCombo(child,dc); EndPaint(child,&ps); return 0; }
    if(message==WM_PRINTCLIENT) { self->paintCombo(child,reinterpret_cast<HDC>(w)); return 0; }
    if(message==WM_SETFOCUS || message==WM_KILLFOCUS) InvalidateRect(child,nullptr,FALSE);
    if(message==WM_NCDESTROY) RemoveWindowSubclass(child,comboProcedure,id);
    return DefSubclassProc(child,message,w,l);
  }
  void build() override {
    syncing=true;
    slider(widthSlider,widthEdit,268,1,80,value.width);
    slider(opacitySlider,opacityEdit,336,5,100,value.opacity*100);
    if(tool==ink::Tool::Pencil) {
      control(L"BUTTON",L"Round pen",WS_TABSTOP|BS_OWNERDRAW,36,440,246,44,roundButton);
      control(L"BUTTON",L"Flat nib",WS_TABSTOP|BS_OWNERDRAW,294,440,246,44,flatButton);
      HWND angle=control(TRACKBAR_CLASSW,L"",WS_TABSTOP|TBS_NOTICKS,154,496,302,32,angleSlider);
      SendMessageW(angle,TBM_SETRANGE,TRUE,MAKELPARAM(0,180));
      SendMessageW(angle,TBM_SETPOS,TRUE,static_cast<LPARAM>(std::lround(value.style.nibAngle)));
      control(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL|ES_CENTER,472,498,68,28,angleEdit);
      SendDlgItemMessageW(window,angleEdit,EM_SETLIMITTEXT,12,0); setNumber(angleEdit,value.style.nibAngle);
      control(L"BUTTON",value.pressure ? L"Pressure response   On" : L"Pressure response   Off",WS_TABSTOP|BS_OWNERDRAW,36,538,504,32,pressureCheck);
      updateNibControls();
    } else if(tool==ink::Tool::Line) {
      combo(patternCombo,36,444,504,true,static_cast<int>(value.style.pattern));
      control(L"BUTTON",snapLabel(),
              WS_TABSTOP|BS_OWNERDRAW,36,496,504,36,snapButton);
    } else if(tool==ink::Tool::Arrow) {
      combo(startCombo,36,454,160,false,static_cast<int>(value.style.start));
      combo(patternCombo,208,454,160,true,static_cast<int>(value.style.pattern));
      combo(endCombo,380,454,160,false,static_cast<int>(value.style.end));
    } else if(tool==ink::Tool::Laser) {
      control(L"BUTTON",L"Choose laser color",WS_TABSTOP|BS_OWNERDRAW,36,434,250,34,colorButton);
      slider(idleSlider,idleEdit,510,5,300,laserIdleSeconds*10);
      setNumber(idleEdit,laserIdleSeconds);
    } else if(isShapeTool(tool)) {
      for(int i=0;i<4;++i)
        control(L"BUTTON",shapeName(static_cast<Shape>(i)),WS_TABSTOP|BS_OWNERDRAW,36+i*129,438,117,40,shapeCircle+i);
      combo(patternCombo,36,516,504,true,static_cast<int>(value.style.pattern));
    }
    const int footer=dialogHeight()-60;
    control(L"BUTTON",L"Cancel",WS_TABSTOP|BS_OWNERDRAW,isShapeTool(tool)?274:318,footer,108,36,IDCANCEL);
    control(L"BUTTON",isShapeTool(tool) ? (shape==Shape::Graph ? L"Save & open graph" : L"Save & use shape") : L"Save settings",
            WS_TABSTOP|BS_OWNERDRAW,isShapeTool(tool)?394:438,footer,isShapeTool(tool)?166:122,36,IDOK);
    syncing=false;
  }
  void updateNibControls() {
    const bool flat=value.style.nib==ink::Nib::Flat;
    EnableWindow(GetDlgItem(window,angleSlider),flat); EnableWindow(GetDlgItem(window,angleEdit),flat);
  }
  const wchar_t *snapLabel() const {
    return lineSnap ? L"Magnetic snapping   On" : L"Magnetic snapping   Off";
  }
  void paintScene(HDC dc) {
    {
      Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
      RECT client{}; GetClientRect(window,&client);
      Gdiplus::SolidBrush background(inkTheme::color(inkTheme::background));
      g.FillRectangle(&background,0,0,client.right,client.bottom);
      auto text=[&](const wchar_t *label,float x,float y,float w,float h,float size=14,COLORREF color=inkTheme::textColor,int weight=FW_NORMAL) {
        inkTheme::drawText(g,label,rect(x,y,w,h),size*unit(),color,weight);
      };
      std::wstring title=std::wstring(toolTitle(tool))+L" settings";
      text(title.c_str(),20,18,540,30,24,inkTheme::textColor,FW_SEMIBOLD);
      text(L"Make this tool feel right for you.",20,50,540,22,13,inkTheme::muted);
      inkTheme::roundedRect(g,rect(20,84,540,120),inkTheme::surface,12*unit());
      text(L"LIVE PREVIEW",36,94,200,18,11,inkTheme::accent,FW_SEMIBOLD);
      Gdiplus::Pen guide(inkTheme::color(inkTheme::border),unit());
      for(int x=40;x<550;x+=18) for(int y=128;y<194;y+=18) g.DrawEllipse(&guide,x*unit(),y*unit(),unit(),unit());
      if(isShapeTool(tool)) DrawShapePreview(g,value,shape,sharedColor,rect(36,113,504,82));
      else DrawToolPreview(g,value,tool,sharedColor,rect(36,113,504,82),lineSnap);
      inkTheme::roundedRect(g,rect(20,220,540,160),inkTheme::surface,12*unit());
      text(L"Width",36,234,200,26,14,inkTheme::textColor,FW_SEMIBOLD);
      text(L"px",500,236,40,22,12,inkTheme::muted);
      text(L"Opacity",36,302,200,26,14,inkTheme::textColor,FW_SEMIBOLD);
      text(L"%",506,304,34,22,12,inkTheme::muted);
      inkTheme::roundedRect(g,rect(20,396,540,static_cast<float>(optionHeight())),inkTheme::surface,12*unit());
      if(tool==ink::Tool::Pencil) {
        text(L"Nib",36,406,504,26,14,inkTheme::textColor,FW_SEMIBOLD);
        text(L"Nib angle",36,496,112,30,13,value.style.nib==ink::Nib::Flat ? inkTheme::textColor : inkTheme::muted);
      } else if(tool==ink::Tool::Arrow) {
        text(L"Build your arrow",36,406,504,26,14,inkTheme::textColor,FW_SEMIBOLD);
        text(L"Start",36,430,160,22,12,inkTheme::muted);
        text(L"Line",208,430,160,22,12,inkTheme::muted);
        text(L"End",380,430,160,22,12,inkTheme::muted);
        text(L"Choose each part independently. The preview updates instantly.",36,508,504,28,12,inkTheme::muted);
      } else if(tool==ink::Tool::Line) {
        text(L"Line style",36,406,504,26,14,inkTheme::textColor,FW_SEMIBOLD);
        text(L"Connect either end to nearby line ends and shape edges.",36,536,504,22,12,inkTheme::muted);
      } else if(tool==ink::Tool::Laser) {
        text(L"Laser color",36,406,504,24,14,inkTheme::textColor,FW_SEMIBOLD);
        const COLORREF rgb=RGB((value.color>>16)&255,(value.color>>8)&255,value.color&255);
        inkTheme::roundedRect(g,rect(304,438,28,26),rgb,6*unit(),rgb,0);
        text(L"Independent laser color",346,436,196,30,12,inkTheme::muted);
        text(L"Clear after idle",36,478,300,26,14,inkTheme::textColor,FW_SEMIBOLD);
        text(L"0.5–30 s",450,480,90,22,12,inkTheme::muted);
        text(L"All laser marks clear together after this pause.",36,544,504,22,12,inkTheme::muted);
      } else if(isShapeTool(tool)) {
        text(L"Choose a shape",36,404,504,26,14,inkTheme::textColor,FW_SEMIBOLD);
        text(L"Outline style",36,486,504,24,14,inkTheme::textColor,FW_SEMIBOLD);
        text(shape==Shape::Graph ? L"Choose a style for the curve, then enter your formula." :
              L"Width, opacity and outline style apply to new shapes.",36,564,504,22,12,inkTheme::muted);
      } else {
        text(L"Your palette, a softer touch",36,410,504,26,14,inkTheme::textColor,FW_SEMIBOLD);
        text(L"Highlighter uses the main color. Width and opacity stay independent.",36,440,504,26,12,inkTheme::muted);
      }
      text(L"Changes apply when you save.",20,static_cast<float>(dialogHeight()-58),isShapeTool(tool)?246.f:284.f,32,12,inkTheme::muted);
    }
  }
  void paint() {
    PAINTSTRUCT ps{}; HDC dc=BeginPaint(window,&ps);
    paintScene(dc); EndPaint(window,&ps);
  }
  void drawChoice(const DRAWITEMSTRUCT &item) {
    using namespace Gdiplus;
    if(item.CtlID>=shapeCircle && item.CtlID<=shapeGraph) {
      inkTheme::drawButton(item,dpi,false,static_cast<int>(shape)==static_cast<int>(item.CtlID)-shapeCircle);
      return;
    }
    const bool isRound=item.CtlID==roundButton;
    const bool selected=item.CtlID==pressureCheck ? value.pressure : item.CtlID==snapButton ? lineSnap :
                        value.style.nib==(isRound ? ink::Nib::Round : ink::Nib::Flat);
    if(item.CtlID==pressureCheck || item.CtlID==snapButton) {
      inkTheme::drawButton(item,dpi,false,selected); return;
    }
    Graphics g(item.hDC); g.SetSmoothingMode(SmoothingModeAntiAlias);
    SolidBrush canvas(inkTheme::color(inkTheme::surface));
    g.FillRectangle(&canvas,static_cast<int>(item.rcItem.left),static_cast<int>(item.rcItem.top),
                    static_cast<int>(item.rcItem.right-item.rcItem.left),static_cast<int>(item.rcItem.bottom-item.rcItem.top));
    RectF r(static_cast<float>(item.rcItem.left)+unit(),static_cast<float>(item.rcItem.top)+unit(),
            static_cast<float>(item.rcItem.right-item.rcItem.left)-2*unit(),static_cast<float>(item.rcItem.bottom-item.rcItem.top)-2*unit());
    inkTheme::roundedRect(g,r,selected ? inkTheme::accentSoft : inkTheme::surface,8*unit(),selected ? inkTheme::accent : inkTheme::border,unit());
    ink::Stroke sample{ink::Tool::Pencil,selected ? 0xFF009791u : 0xFF677781u,8*unit(),
                        {{r.X+18*unit(),r.Y+28*unit()},{r.X+28*unit(),r.Y+10*unit()},{r.X+44*unit(),r.Y+29*unit()},{r.X+57*unit(),r.Y+12*unit()}},{}};
    sample.style.nib=isRound ? ink::Nib::Round : ink::Nib::Flat;
    inkRender::DrawStroke(g,sample);
    RectF label=r; label.X+=74*unit(); label.Width-=82*unit();
    inkTheme::drawText(g,isRound ? L"Round pen" : L"Flat nib / fountain",label,13*unit(),selected ? inkTheme::accent : inkTheme::textColor,selected ? FW_SEMIBOLD : FW_NORMAL);
    if(item.itemState & ODS_FOCUS) { RECT focus=item.rcItem; InflateRect(&focus,-scale(4),-scale(4)); DrawFocusRect(item.hDC,&focus); }
  }
  void drawCombo(const DRAWITEMSTRUCT &item) {
    if(item.itemID==static_cast<UINT>(-1)) return;
    using namespace Gdiplus;
    Graphics g(item.hDC); g.SetSmoothingMode(SmoothingModeAntiAlias);
    const bool selected=(item.itemState & ODS_SELECTED)!=0;
    SolidBrush fill(inkTheme::color(selected ? inkTheme::accentSoft : inkTheme::surface));
    const RectF r(static_cast<float>(item.rcItem.left),static_cast<float>(item.rcItem.top),
                  static_cast<float>(item.rcItem.right-item.rcItem.left),static_cast<float>(item.rcItem.bottom-item.rcItem.top));
    g.FillRectangle(&fill,r);
    ink::Stroke sample{ink::Tool::Arrow,selected ? 0xFF009791u : 0xFF1C2C35u,2.2f*unit(),
                       {{r.X+14*unit(),r.Y+r.Height*.5f},{r.X+72*unit(),r.Y+r.Height*.5f}},{}};
    sample.style.start=ink::EndMarker::None; sample.style.end=ink::EndMarker::None;
    const bool pattern=item.CtlID==patternCombo;
    if(pattern) sample.style.pattern=static_cast<ink::LinePattern>(item.itemID);
    else if(item.CtlID==startCombo) sample.style.start=static_cast<ink::EndMarker>(item.itemID);
    else sample.style.end=static_cast<ink::EndMarker>(item.itemID);
    inkRender::DrawStroke(g,sample);
    RectF label=r; label.X+=86*unit(); label.Width-=90*unit();
    inkTheme::drawText(g,pattern ? patternName(static_cast<int>(item.itemID)) : markerName(static_cast<int>(item.itemID)),
                       label,12*unit(),selected ? inkTheme::accent : inkTheme::textColor);
    if(item.itemState & ODS_FOCUS) DrawFocusRect(item.hDC,&item.rcItem);
  }
  bool readFields() {
    float width=0,opacity=0,angle=value.style.nibAngle,idle=laserIdleSeconds;
    if(!readNumber(widthEdit,1,80,width) || !readNumber(opacityEdit,5,100,opacity) ||
       (tool==ink::Tool::Pencil && !readNumber(angleEdit,0,180,angle)) ||
       (tool==ink::Tool::Laser && !readNumber(idleEdit,.5f,30,idle))) return false;
    if(editedFields & 1) value.width=width;
    if(editedFields & 2) value.opacity=opacity/100;
    if(editedFields & 4) value.style.nibAngle=angle;
    if(editedFields & 8) laserIdleSeconds=idle;
    value.pressure=tool==ink::Tool::Pencil && value.pressure;
    return valid(value);
  }
  LRESULT handle(UINT message,WPARAM w,LPARAM l) override {
    if(message==WM_PAINT) { paint(); return 0; }
    if(message==WM_PRINTCLIENT) { paintScene(reinterpret_cast<HDC>(w)); return 0; }
    if(message==WM_ERASEBKGND) return 1;
    if(message==WM_CTLCOLOREDIT || message==WM_CTLCOLORSTATIC || message==WM_CTLCOLORLISTBOX) {
      HDC dc=reinterpret_cast<HDC>(w); SetTextColor(dc,inkTheme::textColor); SetBkColor(dc,inkTheme::surface);
      return reinterpret_cast<LRESULT>(inkTheme::surfaceBrush());
    }
    if(message==WM_MEASUREITEM) {
      auto &item=*reinterpret_cast<MEASUREITEMSTRUCT *>(l);
      if(item.CtlType==ODT_COMBOBOX) { item.itemHeight=scale(32); return TRUE; }
    }
    if(message==WM_DRAWITEM) {
      const auto &item=*reinterpret_cast<DRAWITEMSTRUCT *>(l);
      if(item.CtlType==ODT_COMBOBOX) { drawCombo(item); return TRUE; }
      if(item.CtlID==roundButton || item.CtlID==flatButton || item.CtlID==pressureCheck || item.CtlID==snapButton ||
         (item.CtlID>=shapeCircle && item.CtlID<=shapeGraph)) { drawChoice(item); return TRUE; }
    }
    if(message==WM_NOTIFY && reinterpret_cast<NMHDR *>(l)->code==NM_CUSTOMDRAW)
      return inkTheme::drawTrackbar(*reinterpret_cast<NMCUSTOMDRAW *>(l),dpi);
    if(message==WM_HSCROLL) {
      const int id=GetDlgCtrlID(reinterpret_cast<HWND>(l));
      const int edit=id==widthSlider ? widthEdit : id==opacitySlider ? opacityEdit : id==angleSlider ? angleEdit : id==idleSlider ? idleEdit : 0;
      if(edit) {
        editedFields |= id==widthSlider ? 1u : id==opacitySlider ? 2u : id==angleSlider ? 4u : 8u;
        const auto position=SendMessageW(reinterpret_cast<HWND>(l),TBM_GETPOS,0,0);
        syncing=true; setNumber(edit,id==idleSlider ? position/10.f : static_cast<float>(position)); syncing=false;
        if(id==widthSlider) value.width=static_cast<float>(position);
        else if(id==opacitySlider) value.opacity=position/100.f;
        else if(id==angleSlider) value.style.nibAngle=static_cast<float>(position);
        else laserIdleSeconds=position/10.f;
        refresh();
      }
      return 0;
    }
    if(message==WM_COMMAND) {
      const int id=LOWORD(w);
      if(id==IDOK) {
        if(!readFields()) { report(L"Use width 1–80, opacity 5–100%, a nib angle from 0–180 degrees, and laser idle time 0.5–30 seconds."); return 0; }
        finish(true); return 0;
      }
      if(id==roundButton || id==flatButton) {
        value.style.nib=id==roundButton ? ink::Nib::Round : ink::Nib::Flat; updateNibControls(); refresh(); return 0;
      }
      if(id==pressureCheck) {
        value.pressure=!value.pressure;
        SetDlgItemTextW(window,pressureCheck,value.pressure ? L"Pressure response   On" : L"Pressure response   Off");
        refresh(); return 0;
      }
      if(id==snapButton) {
        lineSnap=!lineSnap;
        SetDlgItemTextW(window,snapButton,snapLabel());
        refresh(); return 0;
      }
      if(id>=shapeCircle && id<=shapeGraph) {
        shape=static_cast<Shape>(id-shapeCircle);
        SetDlgItemTextW(window,IDOK,shape==Shape::Graph ? L"Save & open graph" : L"Save & use shape");
        refresh(); return 0;
      }
      if(id==colorButton) {
        COLORREF custom[16]{}; CHOOSECOLORW picker{}; picker.lStructSize=sizeof(picker);
        picker.hwndOwner=window; picker.lpCustColors=custom; picker.Flags=CC_FULLOPEN|CC_RGBINIT;
        picker.rgbResult=RGB((value.color>>16)&255,(value.color>>8)&255,value.color&255);
        if(ChooseColorW(&picker)) {
          value.color=0xFF000000u|(GetRValue(picker.rgbResult)<<16)|(GetGValue(picker.rgbResult)<<8)|GetBValue(picker.rgbResult);
          refresh();
        }
        return 0;
      }
      if(HIWORD(w)==CBN_SELCHANGE && (id==patternCombo || id==startCombo || id==endCombo)) {
        const int index=static_cast<int>(SendDlgItemMessageW(window,id,CB_GETCURSEL,0,0));
        if(index>=0) {
          if(id==patternCombo) value.style.pattern=static_cast<ink::LinePattern>(index);
          else if(id==startCombo) value.style.start=static_cast<ink::EndMarker>(index);
          else value.style.end=static_cast<ink::EndMarker>(index);
          refresh();
        }
        return 0;
      }
      if(!syncing && HIWORD(w)==EN_CHANGE && (id==widthEdit || id==opacityEdit || id==angleEdit || id==idleEdit)) {
        editedFields |= id==widthEdit ? 1u : id==opacityEdit ? 2u : id==angleEdit ? 4u : 8u;
        float next=0; const float lo=id==widthEdit ? 1.f : id==opacityEdit ? 5.f : id==idleEdit ? .5f : 0.f;
        const float hi=id==widthEdit ? 80.f : id==opacityEdit ? 100.f : id==idleEdit ? 30.f : 180.f;
        if(readNumber(id,lo,hi,next)) {
          const int sliderId=id==widthEdit ? widthSlider : id==opacityEdit ? opacitySlider : id==angleEdit ? angleSlider : idleSlider;
          SendDlgItemMessageW(window,sliderId,TBM_SETPOS,TRUE,static_cast<LPARAM>(std::lround(id==idleEdit ? next*10 : next)));
          if(id==widthEdit) value.width=next; else if(id==opacityEdit) value.opacity=next/100;
          else if(id==angleEdit) value.style.nibAngle=next; else laserIdleSeconds=next;
          refresh();
        }
      }
    }
    return Modal::handle(message,w,l);
  }
};
inline bool ShowToolSettings(HWND owner,HINSTANCE instance,UINT dpi,ink::Tool tool,Preferences &preferences,
                             unsigned sharedColor=0xFFFF4665) {
  if(tool!=ink::Tool::Pencil && tool!=ink::Tool::Highlighter && tool!=ink::Tool::Laser &&
     tool!=ink::Tool::Line && tool!=ink::Tool::Arrow) return false;
  ToolEditor editor(tool,forTool(preferences,tool),sharedColor);
  editor.lineSnap=preferences.lineSnap;
  editor.laserIdleSeconds=preferences.laserIdleSeconds;
  const std::wstring title=std::wstring(toolTitle(tool))+L" settings";
  if(!editor.run(owner,instance,dpi,title.c_str(),580,editor.dialogHeight())) return false;
  forTool(preferences,tool)=editor.value;
  if(tool==ink::Tool::Line) preferences.lineSnap=editor.lineSnap;
  if(tool==ink::Tool::Laser) preferences.laserIdleSeconds=editor.laserIdleSeconds;
  return true;
}
inline bool ShowShapesSettings(HWND owner,HINSTANCE instance,UINT dpi,Preferences &preferences,
                               unsigned sharedColor=0xFFFF4665) {
  ToolEditor editor(ink::Tool::Circle,preferences.shapes,sharedColor);
  editor.shape=preferences.shape;
  if(!editor.run(owner,instance,dpi,L"Shapes settings",580,editor.dialogHeight())) return false;
  preferences.shapes=editor.value;
  preferences.shape=editor.shape;
  return true;
}
} // namespace inkSettings
#endif
