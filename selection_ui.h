// Included by main.cpp after its application state and persistence helpers.
#ifndef PENICILLIN_SELECTION_UI_H
#define PENICILLIN_SELECTION_UI_H
#include "selection_core.h"
static std::vector<std::size_t> selected;
static std::vector<ink::Point> lasso;
static std::vector<Stroke> selectionBase, selectionPreview;
enum class SelectionDrag { None, Lasso, Move, Scale, Rotate };
static SelectionDrag selectionDrag=SelectionDrag::None;
static ink::Point selectionStart{}, selectionCenter{};
static bool selectionMoved=false;
static HWND selectionBar=nullptr;
static void Action(int);
static ink::Bounds SelectionBounds() {
  return inkSelection::selectedBounds(selectionPreview.empty()?doc.strokes:selectionPreview,selected);
}
static ink::Point RotationHandle(ink::Bounds r) {
  return {(r.left+r.right)*.5f,std::max(float(Scale(10)),r.top-Scale(28))};
}
static void ClearSelection() {
  selected.clear(); lasso.clear(); selectionBase.clear(); selectionPreview.clear();
  selectionDrag=SelectionDrag::None;
  if(selectionBar) ShowWindow(selectionBar,SW_HIDE);
}
static LRESULT CALLBACK SelectionBarProc(HWND h,UINT m,WPARAM w,LPARAM l) {
  if(m==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
  if(m==WM_PAINT) {
    PAINTSTRUCT ps; HDC dc=BeginPaint(h,&ps); int saved=SaveDC(dc); LogicalDC(dc);
    RECT r{0,0,350,42}; HBRUSH bg=CreateSolidBrush(RGB(244,249,250));
    FillRect(dc,&r,bg); DeleteObject(bg); SetBkMode(dc,TRANSPARENT);
    HFONT f=CreateFontW(-13,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
      OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    auto old=SelectObject(dc,f); SetTextColor(dc,RGB(26,62,69));
    const wchar_t* labels[]={L"Color",L"Save",L"Delete",L"90\u00b0",L"Done"};
    for(int i=0;i<5;++i) { RECT b{4+i*69,4,70+i*69,38};
      DrawTextW(dc,labels[i],-1,&b,DT_CENTER|DT_VCENTER|DT_SINGLELINE); }
    SelectObject(dc,old); DeleteObject(f); RestoreDC(dc,saved); EndPaint(h,&ps); return 0;
  }
  if(m==WM_LBUTTONDOWN && !modal) {
    const POINT p=UiPoint(l); const int i=(p.x-4)/69;
    if(p.x>=4 && i>=0 && i<5 && p.y>=4 && p.y<38) {
      const int ids[]={43,45,44,47,46}; Action(ids[i]);
    }
    return 0;
  }
  return DefWindowProcW(h,m,w,l);
}
static void PositionSelectionBar() {
  if(selected.empty() || tool!=Tool::Lasso || inkHidden || modal) {
    if(selectionBar) ShowWindow(selectionBar,SW_HIDE); return;
  }
  // Hidden-window tests intentionally never create an on-screen control.
  if(!bar || !IsWindowVisible(bar)) return;
  if(!selectionBar) {
    WNDCLASSW wc{}; wc.hInstance=instance; wc.lpfnWndProc=SelectionBarProc;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.lpszClassName=L"Penicillin.SelectionBar.v14";
    RegisterClassW(&wc);
    selectionBar=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
      wc.lpszClassName,L"Selection: color, save, delete, rotate, done",WS_POPUP,
      0,0,Scale(350),Scale(42),bar,nullptr,instance,nullptr);
  }
  const auto r=SelectionBounds();
  int x=std::clamp(int(r.left),0,std::max(0,sw-Scale(350)));
  int y=int(r.bottom)+Scale(12);
  if(y+Scale(42)>sh) y=std::max(0,int(r.top)-Scale(80));
  SetWindowPos(selectionBar,HWND_TOPMOST,x,y,Scale(350),Scale(42),SWP_NOACTIVATE);
  ShowWindow(selectionBar,SW_SHOWNOACTIVATE);
}
static void DrawSelection(Graphics &g) {
  if(tool!=Tool::Lasso) return;
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  Pen edge(Color(255,19,148,147),1.5f); edge.SetDashStyle(DashStyleDash);
  if(selectionDrag==SelectionDrag::Lasso && lasso.size()>1) {
    std::vector<PointF> points; for(auto p:lasso) points.push_back({p.x,p.y});
    g.DrawLines(&edge,points.data(),(INT)points.size());
    g.DrawLine(&edge,points.back(),points.front());
  }
  if(selected.empty()) return;
  auto r=SelectionBounds();
  g.DrawRectangle(&edge,r.left,r.top,std::max(1.f,r.right-r.left),std::max(1.f,r.bottom-r.top));
  const auto rotation=RotationHandle(r);
  const float cx=rotation.x, top=rotation.y, radius=float(Scale(5));
  edge.SetDashStyle(DashStyleSolid); g.DrawLine(&edge,cx,r.top,cx,top);
  SolidBrush handle(Color(255,255,255,255));
  for(ink::Point p: {ink::Point{r.left,r.top}, {r.right,r.top},{r.right,r.bottom},{r.left,r.bottom},{cx,top}}) {
    g.FillEllipse(&handle,p.x-radius,p.y-radius,radius*2,radius*2);
    g.DrawEllipse(&edge,p.x-radius,p.y-radius,radius*2,radius*2);
  }
}
static void SelectionBegin(ink::Point p) {
  selectionMoved=false; selectionStart=p; selectionBase.clear(); selectionPreview.clear();
  if(selectionBar) ShowWindow(selectionBar,SW_HIDE);
  if(!selected.empty()) {
    auto r=SelectionBounds(); selectionCenter={(r.left+r.right)*.5f,(r.top+r.bottom)*.5f};
    if(ink::distance(p,RotationHandle(r))<=Scale(13)) selectionDrag=SelectionDrag::Rotate;
    else {
      selectionDrag=SelectionDrag::None;
      const ink::Point corners[]={{r.left,r.top},{r.right,r.top},{r.right,r.bottom},{r.left,r.bottom}};
      for(int i=0;i<4;++i) if(ink::distance(p,corners[i])<=Scale(13)) {
        selectionDrag=SelectionDrag::Scale; selectionCenter=corners[(i+2)%4]; break;
      }
      if(selectionDrag==SelectionDrag::None && p.x>=r.left && p.x<=r.right && p.y>=r.top && p.y<=r.bottom)
        selectionDrag=SelectionDrag::Move;
    }
    if(selectionDrag!=SelectionDrag::None) { selectionBase=doc.strokes; return; }
  }
  ClearSelection(); selectionDrag=SelectionDrag::Lasso; lasso={p};
}
static void SelectionMove(ink::Point p) {
  if(selectionDrag==SelectionDrag::Lasso) {
    if(lasso.size()<10000 && ink::distance(lasso.back(),p)>=1.f) lasso.push_back(p);
  } else if(selectionDrag!=SelectionDrag::None) {
    selectionMoved=ink::distance(selectionStart,p)>.5;
    float dx=0,dy=0,scale=1,angle=0;
    if(selectionDrag==SelectionDrag::Move) { dx=p.x-selectionStart.x; dy=p.y-selectionStart.y; }
    if(selectionDrag==SelectionDrag::Scale) {
      const double original=ink::distance(selectionStart,selectionCenter);
      if(original>1) scale=float(std::clamp(ink::distance(p,selectionCenter)/original,.05,20.0));
    }
    if(selectionDrag==SelectionDrag::Rotate) {
      angle=float(std::atan2(p.y-selectionCenter.y,p.x-selectionCenter.x)-
                  std::atan2(selectionStart.y-selectionCenter.y,selectionStart.x-selectionCenter.x));
      if(GetAsyncKeyState(VK_SHIFT)&0x8000) { const float step=3.14159265358979323846f/12; angle=std::round(angle/step)*step; }
    }
    selectionPreview=inkSelection::transformSelection(selectionBase,selected,selectionCenter,dx,dy,scale,angle);
  }
  QueueRender();
}
static void SelectionFinish(bool commit) {
  if(selectionDrag==SelectionDrag::Lasso && commit) {
    selected=inkSelection::selectLasso(doc.strokes,lasso);
    status=selected.empty()? L"No ink selected. Draw a loop around the ink." :
      std::to_wstring(selected.size())+L" strokes | drag to move, corners resize, top handle rotates";
  } else if(commit && selectionMoved && !selectionPreview.empty()) {
    if(doc.replace(std::move(selectionPreview))) Changed();
    else Error(L"This transformation exceeds the drawing limits. The original ink is unchanged.");
  }
  selectionBase.clear(); selectionPreview.clear(); lasso.clear(); selectionDrag=SelectionDrag::None;
  Render(); RepaintUI(); PositionSelectionBar();
}
static void RecolorSelected() {
  if(selected.empty()) return;
  if(doc.replace(inkSelection::recolorSelection(doc.strokes,selected,color))) Changed();
  PositionSelectionBar();
}
#endif
