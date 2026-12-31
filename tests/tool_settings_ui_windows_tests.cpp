// Actual native settings controls, always hidden; no modal UI or global input.
#include "../tool_settings_win.h"
#include <cstdlib>
#include <iostream>
#include <set>
static void expect(bool value,const char *message) {
  if(!value) { std::cerr<<"FAIL: "<<message<<'\n'; std::exit(1); }
}
static void click(HWND window,int id) {
  HWND child=GetDlgItem(window,id); expect(child!=nullptr,"control exists");
  SendMessageW(window,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),reinterpret_cast<LPARAM>(child));
}
static void checkShapePreviews() {
  Gdiplus::Bitmap image(504,82,PixelFormat32bppARGB);
  inkSettings::ToolSettings settings;
  settings.opacity=.5f;
  for(auto shape : {inkSettings::Shape::Circle, inkSettings::Shape::Square,
                    inkSettings::Shape::Rectangle, inkSettings::Shape::Graph}) {
    std::set<std::vector<unsigned char>> previews;
    for(int pattern=0;pattern<=static_cast<int>(ink::LinePattern::Wave);++pattern) {
      settings.style.pattern=static_cast<ink::LinePattern>(pattern);
      {
        Gdiplus::Graphics graphics(&image);
        graphics.Clear(Gdiplus::Color(0,0,0,0));
        inkSettings::DrawShapePreview(graphics,settings,shape,0xff8844cau,{0,0,504,82});
        expect(graphics.GetLastStatus()==Gdiplus::Ok,"shape preview draws successfully");
      }
      std::vector<unsigned char> pixels;
      for(int y=0;y<82;++y) for(int x=0;x<504;++x) {
        Gdiplus::Color pixel;
        image.GetPixel(x,y,&pixel);
        pixels.push_back(pixel.GetAlpha());
      }
      const auto alpha=*std::max_element(pixels.begin(),pixels.end());
      expect(alpha>=123 && alpha<=130,"shape preview reflects fractional opacity");
      expect(previews.insert(std::move(pixels)).second,"each shape displays seven distinct outline styles");
    }
  }
}
static void paintControls(HWND window) {
  HDC desktop=GetDC(nullptr); HDC memory=CreateCompatibleDC(desktop);
  HBITMAP bitmap=CreateCompatibleBitmap(desktop,2048,2048); HGDIOBJ old=SelectObject(memory,bitmap);
  expect(memory && bitmap,"offscreen control drawing target exists");
  RECT client{}; GetClientRect(window,&client);
  SendMessageW(window,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(memory),PRF_CLIENT);
  for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
    wchar_t kind[32]{}; GetClassNameW(child,kind,32);
    RECT bounds{}; GetWindowRect(child,&bounds); MapWindowPoints(nullptr,window,reinterpret_cast<POINT *>(&bounds),2);
    expect(bounds.left>=0 && bounds.top>=0 && bounds.right<=client.right && bounds.bottom<=client.bottom,
           "settings controls fit client at fitted DPI");
    DRAWITEMSTRUCT item{}; item.CtlID=GetDlgCtrlID(child); item.hwndItem=child; item.hDC=memory;
    GetClientRect(child,&item.rcItem); item.itemAction=ODA_DRAWENTIRE;
    if(wcscmp(kind,L"Button")==0) {
      item.CtlType=ODT_BUTTON;
      for(UINT state : {0u,static_cast<UINT>(ODS_FOCUS),static_cast<UINT>(ODS_SELECTED),static_cast<UINT>(ODS_DISABLED)}) {
        item.itemState=state;
        expect(SendMessageW(window,WM_DRAWITEM,item.CtlID,reinterpret_cast<LPARAM>(&item))==TRUE,
               "every settings button draws without recursion");
      }
    } else if(wcscmp(kind,L"ComboBox")==0) {
      item.CtlType=ODT_COMBOBOX;
      const auto count=SendMessageW(child,CB_GETCOUNT,0,0);
      for(int i=0;i<count;++i) {
        item.itemID=static_cast<UINT>(i);
        expect(SendMessageW(window,WM_DRAWITEM,item.CtlID,reinterpret_cast<LPARAM>(&item))==TRUE,
               "each pictorial marker/pattern draws");
      }
    }
  }
  SelectObject(memory,old); DeleteObject(bitmap); DeleteDC(memory); ReleaseDC(nullptr,desktop);
  expect(!IsWindowVisible(window),"settings windows stay hidden");
}
int main() {
  Gdiplus::GdiplusStartupInput input; ULONG_PTR token=0;
  expect(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok,"GDI+ starts");
  HINSTANCE app=GetModuleHandleW(nullptr);
  checkShapePreviews();
  {
    for(UINT dpi : {96u,144u,192u,288u}) for(ink::Tool tool : {ink::Tool::Pencil,ink::Tool::Highlighter,ink::Tool::Laser,ink::Tool::Line,ink::Tool::Arrow,ink::Tool::Circle}) {
      inkSettings::Preferences original;
      inkSettings::ToolEditor editor(tool,inkSettings::forTool(original,tool),0xFF337799);
      HWND window=editor.createWindow(nullptr,app,dpi,L"Hidden settings test",580,editor.dialogHeight());
      expect(window!=nullptr,"each settings dialog constructs with real controls");
      paintControls(window);
      SetDlgItemTextW(window,411,L"7.25"); SetDlgItemTextW(window,413,L"42.5");
      expect(editor.value.width==7.25f && editor.value.opacity==.425f,"native width/opacity edits update live preview precisely");
      if(tool==ink::Tool::Pencil) {
        click(window,417); // Flat nib.
        expect(editor.value.style.nib==ink::Nib::Flat && IsWindowEnabled(GetDlgItem(window,419)),"flat nib enables angle control");
        SetDlgItemTextW(window,419,L"72.5"); click(window,414);
        expect(editor.value.style.nibAngle==72.5f && editor.value.pressure,"nib angle and pressure update independently");
        paintControls(window);
      }
      if(tool==ink::Tool::Line || tool==ink::Tool::Arrow || inkSettings::isShapeTool(tool)) {
        HWND combo=GetDlgItem(window,420); SendMessageW(combo,CB_SETCURSEL,6,0);
        SendMessageW(window,WM_COMMAND,MAKEWPARAM(420,CBN_SELCHANGE),reinterpret_cast<LPARAM>(combo));
        expect(editor.value.style.pattern==ink::LinePattern::Wave,"line style selection updates preview");
      }
      if(tool==ink::Tool::Line) {
        expect(!editor.lineSnap,"line snapping defaults off");
        click(window,423); expect(editor.lineSnap,"line snapping can be enabled");
        wchar_t label[64]{}; GetDlgItemTextW(window,423,label,64);
        expect(wcsstr(label,L"Magnetic") && wcsstr(label,L"On"),"magnetic toggle describes endpoint snapping");
        paintControls(window);
        click(window,423); expect(!editor.lineSnap,"line snapping can be disabled again");
      }
      if(tool==ink::Tool::Laser) {
        SetDlgItemTextW(window,425,L"0.5");
        expect(editor.laserIdleSeconds==.5f,"laser idle accepts half-second minimum");
        SetDlgItemTextW(window,425,L"30");
        expect(editor.laserIdleSeconds==30,"laser idle accepts thirty-second maximum");
        SetDlgItemTextW(window,425,L"30.1");
        expect(editor.laserIdleSeconds==30,"invalid idle edit does not affect preview value");
        SetDlgItemTextW(window,425,L"3.75");
        expect(editor.laserIdleSeconds==3.75f,"laser idle edit preserves fractional seconds");
        SendDlgItemMessageW(window,424,TBM_SETPOS,TRUE,57);
        SendMessageW(window,WM_HSCROLL,TB_THUMBPOSITION,reinterpret_cast<LPARAM>(GetDlgItem(window,424)));
        expect(editor.laserIdleSeconds==5.7f,"laser slider converts tenths of a second");
      }
      if(inkSettings::isShapeTool(tool)) {
        for(int i=0;i<4;++i) {
          click(window,426+i);
          expect(static_cast<int>(editor.shape)==i && !editor.accepted && IsWindow(window),
                 "shape choices including graph only update preview before affirmative save");
          paintControls(window);
        }
        wchar_t label[64]{}; GetDlgItemTextW(window,IDOK,label,64);
        expect(wcscmp(label,L"Save & open graph")==0,"graph affirmative button says it opens the graph editor");
        click(window,427); GetDlgItemTextW(window,IDOK,label,64);
        expect(wcscmp(label,L"Save & use shape")==0,"drawable shape affirmative button says it activates the tool");
      }
      if(tool==ink::Tool::Arrow) {
        for(int id : {421,422}) {
          HWND combo=GetDlgItem(window,id); SendMessageW(combo,CB_SETCURSEL,id==421 ? 12 : 2,0);
          SendMessageW(window,WM_COMMAND,MAKEWPARAM(id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(combo));
        }
        expect(editor.value.style.start==ink::EndMarker::Circle && editor.value.style.end==ink::EndMarker::Triangle &&
               editor.value.style.pattern==ink::LinePattern::Wave,"arrow start/line/end remain independent");
      }
      click(window,IDOK); expect(editor.accepted && !editor.window,"Save accepts and closes cleanly");
    }
    inkSettings::ToolSettings settings; settings.width=7.25314f; settings.opacity=.37293f; settings.style.nibAngle=72.135f;
    inkSettings::ToolEditor unchanged(ink::Tool::Pencil,settings);
    HWND window=unchanged.createWindow(nullptr,app,96,L"Hidden exact settings test",580,unchanged.dialogHeight());
    click(window,IDOK);
    expect(unchanged.value.width==settings.width && unchanged.value.opacity==settings.opacity &&
           unchanged.value.style.nibAngle==settings.style.nibAngle,"opening and saving preserves exact unedited decimal values");
    inkSettings::Preferences original; const auto serialized=inkSettings::serialize(original);
    inkSettings::ToolEditor canceled(ink::Tool::Arrow,original.arrow);
    window=canceled.createWindow(nullptr,app,96,L"Hidden cancellation test",580,canceled.dialogHeight());
    SetDlgItemTextW(window,411,L"55"); click(window,IDCANCEL);
    expect(!canceled.accepted && !canceled.window && inkSettings::serialize(original)==serialized,
           "Cancel never mutates caller settings");
    inkSettings::ToolEditor shapeCanceled(ink::Tool::Circle,original.shapes);
    window=shapeCanceled.createWindow(nullptr,app,96,L"Hidden graph choice cancellation",580,shapeCanceled.dialogHeight());
    click(window,429); SetDlgItemTextW(window,411,L"23"); click(window,IDCANCEL);
    expect(!shapeCanceled.accepted && !shapeCanceled.window && inkSettings::serialize(original)==serialized,
           "Cancel after choosing graph neither applies settings nor accepts graph opening");
    inkSettings::ToolEditor preciseLaser(ink::Tool::Laser,original.laser);
    preciseLaser.laserIdleSeconds=2.34567f;
    window=preciseLaser.createWindow(nullptr,app,96,L"Hidden exact idle duration",580,preciseLaser.dialogHeight());
    click(window,IDOK);
    expect(preciseLaser.laserIdleSeconds==2.34567f,"unedited laser duration retains exact saved precision");
  }
  Gdiplus::GdiplusShutdown(token);
  std::cout<<"Hidden native tool dialogs, pictorial choices, live settings, DPI layout and Save/Cancel passed.\n";
}
