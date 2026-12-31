// Exercise application wiring against real Win32/GDI+ APIs without launching
// wWinMain, displaying windows, injecting input, or accessing the user's files.
#include "../main.cpp"
#include <cstdlib>
#include <iostream>

static void expect(bool passed, const char *message) {
  if (!passed) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}

class AppTestContext {
public:
  std::wstring drawingPath, textPath, pngPath, otherPath;

  AppTestContext() {
    instance = GetModuleHandleW(nullptr);
    GdiplusStartupInput input;
    expect(GdiplusStartup(&gdip, &input, nullptr) == Ok, "GDI+ starts");
    wchar_t temp[MAX_PATH]{};
    const DWORD size = GetTempPathW(MAX_PATH, temp);
    expect(size > 0 && size < MAX_PATH, "temporary folder is available");
    dataDir = std::wstring(temp) + L"Penicillin-app-test-profile-" +
              std::to_wstring(GetCurrentProcessId()) + L"-" +
              std::to_wstring(GetTickCount64());
    expect(CreateDirectoryW(dataDir.c_str(), nullptr) != FALSE,
           "isolated test profile is created");
    drawingPath = Path(L"\u0637\u0631\u0627\u062d\u06cc.bzink");
    textPath = Path(L"\u0645\u062a\u0646.txt");
    pngPath = Path(L"\u062a\u0635\u0648\u06cc\u0631.png");
    otherPath = Path(L"other-drawing.bzink");

    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"Penicillin.HiddenIntegrationTest";
    expect(RegisterClassW(&wc) != 0, "hidden test class is registered");
    sw = 320;
    sh = 200;
    bar = CreateWindowExW(0, wc.lpszClassName, L"Test message owner", 0,
                          0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
    overlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW |
                                  WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                              wc.lpszClassName, L"Hidden test canvas", WS_POPUP,
                              0, 0, sw, sh, nullptr, nullptr, instance, nullptr);
    expect(bar && overlay, "message-only owner and hidden canvas are created");
    tool = Tool::Pencil;
    color = 0xFF2266CC;
    thickness = 4;
    drawing = false;
    penActive = false;
    dirty = false;
    modal = false;
    inkHidden = false;
    historyContainsOpen = false;
    sceneDirty = true;
    boardMode = 0;
    status = L"Hidden integration test";
    toastLast = status; // Prevent status notifications from displaying a toast.
    expectHidden();
  }

  static void expectHidden() {
    expect(!IsWindowVisible(bar) && !IsWindowVisible(overlay) && !toast,
           "integration test never displays application windows");
  }

  ~AppTestContext() {
    ReleaseCapture();
    for (UINT_PTR timer : {7u, 8u, 9u, 11u, 12u, 13u, 14u})
      KillTimer(bar, timer);
    shortcuts.unregisterAll();
    FreeCanvas();
    DestroyWindow(overlay);
    DestroyWindow(bar);
    overlay = bar = nullptr;
    UnregisterClassW(L"Penicillin.HiddenIntegrationTest", instance);
    GdiplusShutdown(gdip);
    gdip = 0;
    // These exact files belong to the unique directory created above. No
    // recursive cleanup and no reads or writes to the real app profile.
    DeleteFileW(drawingPath.c_str());
    DeleteFileW(textPath.c_str());
    DeleteFileW(pngPath.c_str());
    DeleteFileW(otherPath.c_str());
    DeleteFileW(Path(L"settings.txt").c_str());
    DeleteFileW(Path(L"tools-v14.txt").c_str());
    DeleteFileW(Path(L"tools-v15.txt").c_str());
    DeleteFileW(Path(L"tools-v16.txt").c_str());
    expect(RemoveDirectoryW(dataDir.c_str()) != FALSE,
           "test profile is removed with no temporary files left behind");
  }
};

static void drawingAndHistory(AppTestContext &context) {
  Render();
  expect(settledInk && !sceneDirty && canvasW == sw && canvasH == sh,
         "hidden Render initializes the cached canvas");
  BeginDraw({20, 30});
  expect(drawing && pending.points.size() == 1,
         "BeginDraw starts a pending application stroke");
  MoveDraw({80, 30});
  MoveDraw({140, 30});
  expect(pending.points.size() == 3 && renderQueued,
         "MoveDraw retains input and queues rendering");
  inkHidden = true;
  EndDraw();
  expect(!drawing && !penActive && pending.points.empty(),
         "EndDraw releases pending input state");
  expect(doc.strokes.size() == 1 && doc.canUndo() && dirty && sceneDirty,
         "committing while hidden changes document, history and cache state");
  expect(doc.strokes.front().color == color &&
             doc.strokes.front().width == thickness,
         "application stroke keeps selected color and fixed width");
  inkHidden = false;
  Render();
  Color pixel;
  expect(!sceneDirty && settledInk->GetPixel(80, 30, &pixel) == Ok &&
             pixel.GetA() == 255 && pixel.GetB() == 0xCC,
         "visible-state rendering refreshes the cache without showing its window");
  Action(4);
  expect(doc.strokes.empty() && doc.canRedo(), "application Undo removes stroke");
  expect(settledInk->GetPixel(80, 30, &pixel) == Ok && pixel.GetA() == 0,
         "Undo invalidates cached ink");
  Action(5);
  expect(doc.strokes.size() == 1, "application Redo restores stroke");

  tool = Tool::Eraser;
  BeginDraw({50, 30});
  MoveDraw({90, 30});
  EndDraw();
  expect(doc.strokes.empty(), "application eraser removes intersected stroke");
  Action(4);
  expect(doc.strokes.size() == 1, "one Undo restores the eraser gesture");

  const std::string beforeOpen = doc.serialize();
  ink::Document imported;
  expect(imported.commit({Tool::Line, 0xFFCC4422, 5, {{10, 100}, {200, 100}}}),
         "second document fixture is valid");
  const std::string afterOpen = imported.serialize();
  expect(doc.load(afterOpen), "application document can import an editable drawing");
  historyContainsOpen = true;
  currentFile = context.otherPath;
  Action(4);
  expect(doc.serialize() == beforeOpen && currentFile.empty(),
         "Undo after Open detaches the filename instead of overwriting the opened file");
  currentFile = context.otherPath;
  Action(5);
  expect(doc.serialize() == afterOpen && currentFile.empty(),
         "Redo through Open history also detaches the filename");
  historyContainsOpen = false;
  currentFile = context.drawingPath;
  Action(4);
  expect(doc.serialize() == beforeOpen && currentFile == context.drawingPath,
         "ordinary same-document Undo preserves the quick-save path");
  AppTestContext::expectHidden();
}

static void transientLaser() {
  const std::string savedInk = doc.serialize();
  tool = Tool::Laser;
  dirty = false;
  BeginDraw({20, 60});
  MoveDraw({80, 60});
  EndDraw();
  expect(laserStrokes.size() == 1 && doc.serialize() == savedInk && !dirty,
         "laser stroke is transient and does not dirty the editable drawing");
  laserStrokes.front().time = GetTickCount64() - 1101;
  Render();
  expect(laserStrokes.size()==1,"laser does not fade each old stroke individually");
  BeginDraw({20,90}); MoveDraw({90,90}); EndDraw();
  expect(laserStrokes.size()==2,"continued laser writing preserves the complete session");
  toolPreferences.laserIdleSeconds = 5;
  lastLaserInput = GetTickCount64() - 3000;
  BarProc(bar, WM_TIMER, 11, 0);
  expect(laserStrokes.size()==2, "custom five-second idle interval keeps the entire session");
  toolPreferences.laserIdleSeconds = .5f;
  lastLaserInput = GetTickCount64() - 501;
  inkHidden = true;
  BarProc(bar, WM_TIMER, 11, 0);
  expect(laserStrokes.empty(), "laser expires even while ink is hidden");
  expect(KillTimer(bar, 11) == FALSE, "last expired laser stops its timer");
  toolPreferences.laserIdleSeconds = 2;
  inkHidden = false;
  tool = Tool::Pencil;
  Render();
  AppTestContext::expectHidden();
}

static void selectionAndToolSettings() {
  doc.clear(); doc.resetHistory();
  expect(doc.commit({Tool::Pencil,0x80446688,4,{{80,80},{100,95},{120,80}}}),"selection ink fixture");
  expect(doc.commit({Tool::Line,0xFF224466,2,{{230,120},{260,140}}}),"outside selection fixture");
  const auto original=doc.serialize();
  tool=Tool::Lasso;
  BeginDraw({60,60}); MoveDraw({150,60}); MoveDraw({150,110}); MoveDraw({60,110}); MoveDraw({60,60}); EndDraw();
  expect(selected.size()==1 && selected[0]==0,"lasso selects enclosed ink, excludes outside stroke");
  BeginDraw({100,88}); MoveDraw({130,108});
  expect(doc.serialize()==original && !selectionPreview.empty(),"drag preview does not mutate saved document");
  EndDraw();
  expect(doc.strokes[0].points[0].x==110 && doc.strokes[0].points[0].y==100,
         "selection drag moves exactly the selected stroke");
  expect(doc.strokes[1].points[0].x==230,"outside selection is unchanged");
  expect(doc.undo() && doc.serialize()==original,"selection drag is one undo action");
  sceneDirty=true;
  BeginDraw({100,88}); MoveDraw({130,108}); Action(107);
  expect(!drawing && doc.strokes[0].points[0].x==110 &&
             doc.strokes[0].color==(0x80000000u|(favorites[7]&0xffffff)),
         "changing color during a transform finishes the move before recoloring");
  expect(doc.undo() && doc.strokes[0].points[0].x==110,"color change undo preserves the finished move");
  expect(doc.undo() && doc.serialize()==original,"second undo restores original position");
  sceneDirty=true;
  BeginDraw({100,88}); MoveDraw({160,150}); EndDraw(false);
  expect(doc.serialize()==original,"canceled selection preview preserves ink");
  color=0xFFCC7733; RecolorSelected();
  expect(doc.strokes[0].color==0x80CC7733,"recolor selection preserves opacity");
  Action(44);
  expect(doc.strokes.size()==1 && selected.empty(),"selection delete removes only selected ink");
  expect(doc.undo() && doc.strokes.size()==2,"selection delete can be undone");
  ClearSelection();
  toolPreferences.pen.width=7; toolPreferences.pen.opacity=.5f; toolPreferences.pen.pressure=true;
  toolPreferences.highlighter.width=22; toolPreferences.highlighter.opacity=.25f;
  toolPreferences.laser.width=3; toolPreferences.laser.opacity=.75f; toolPreferences.laser.color=0xFF00AA77;
  tool=Tool::Pencil; BeginDraw({10,10,.25f}); MoveDraw({80,10,.9f});
  expect(pending.width==7 && (pending.color>>24)==128 && pending.points[0].pressure==.25f,
         "pen gets independent width, alpha and pressure samples");
  straightenStarted=1000; straightenWaiting=true;
  UpdateStraightenHold(1999,true);
  expect(pending.tool==Tool::Pencil,"less than one second does not straighten or clear ink");
  UpdateStraightenHold(2000,true);
  expect(pending.tool==Tool::Line && pending.points.size()==2 && !straightenWaiting,
         "hold action converts active handwriting to its endpoint line");
  MoveDraw({100,30}); EndDraw();
  expect(doc.strokes.back().tool==Tool::Line && doc.strokes.back().points.back().x==100,
         "straightened stroke stays a line until pen release");
  BeginDraw({20,20}); straightenWaiting=true; straightenStarted=2000;
  UpdateStraightenHold(2500,false);
  expect(pending.tool==Tool::Pencil && !straightenWaiting,"releasing a short hold cancels without clearing");
  EndDraw(false);
  tool=Tool::Highlighter; BeginDraw({10,20,.2f});
  expect(pending.width==22 && (pending.color>>24)==64 && pending.points[0].pressure==1,
         "highlighter has independent settings and shared RGB with constant pressure");
  EndDraw(false);
  tool=Tool::Laser; BeginDraw({10,30,.3f});
  expect(pending.width==3 && pending.color==0xBF00AA77 && pending.points[0].pressure==1,
         "laser uses its independent color, width and opacity");
  EndDraw(false);
  tool=Tool::Pencil; ChangeWidth(1);
  expect(toolPreferences.pen.width==8 && toolPreferences.highlighter.width==22 && toolPreferences.laser.width==3,
         "width adjustment cannot modify another drawing tool");
  POINTER_PEN_INFO info{}; info.penMask=PEN_MASK_PRESSURE; info.pressure=256;
  expect(PenPressure(info)>.15f && PenPressure(info)<1,"Windows pressure sample scales into a usable width");
  info.penMask=0; expect(PenPressure(info)==1,"missing pressure device data falls back to full width");
  toolPreferences={}; tool=Tool::Pencil; color=0xFF2266CC; thickness=4;
  AppTestContext::expectHidden();
}

static void styledToolsAndMigration() {
  toolPreferences={};
  toolPreferences.pen.style.nib=ink::Nib::Flat;
  toolPreferences.pen.style.nibAngle=30;
  tool=Tool::Pencil; BeginDraw({20,20}); MoveDraw({100,40});
  expect(pending.style.nib==ink::Nib::Flat && pending.style.nibAngle==30,
         "pen settings create a real flat-nib stroke");
  EndDraw();
  const auto flat=doc.strokes.back();
  toolPreferences.pen.style.nib=ink::Nib::Round;
  expect(flat.style.nib==ink::Nib::Flat,"changing settings cannot mutate committed nibs");
  toolPreferences.line.width=9; toolPreferences.line.opacity=.4f;
  toolPreferences.line.style.pattern=ink::LinePattern::Wave;
  toolPreferences.arrow.width=6;
  toolPreferences.arrow.style.pattern=ink::LinePattern::DashDot;
  toolPreferences.arrow.style.start=ink::EndMarker::Circle;
  toolPreferences.arrow.style.end=ink::EndMarker::Triangle;
  tool=Tool::Line; BeginDraw({20,60}); MoveDraw({160,60});
  expect(pending.width==9 && (pending.color>>24)==102 && pending.style.pattern==ink::LinePattern::Wave,
         "line settings flow through actual drawing input");
  EndDraw(); ChangeWidth(1);
  expect(toolPreferences.line.width==10 && toolPreferences.arrow.width==6 && toolPreferences.pen.width==4,
         "line wheel width is independent of arrow and pen");
  tool=Tool::Arrow; BeginDraw({20,90}); MoveDraw({170,90});
  expect(pending.width==6 && pending.style.pattern==ink::LinePattern::DashDot &&
         pending.style.start==ink::EndMarker::Circle && pending.style.end==ink::EndMarker::Triangle,
         "arrow start, body and end all reach the renderer");
  EndDraw();
  toolPreferences.shapes.width=13;
  toolPreferences.shapes.style.pattern=ink::LinePattern::Dot;
  toolPreferences.shape=inkSettings::Shape::Graph;
  toolPreferences.laserIdleSeconds=7.5f;
  toolPreferences.lineSnap=true;
  Settings(true); const auto settings=inkSettings::serialize(toolPreferences);
  toolPreferences={}; Settings(false);
  expect(inkSettings::serialize(toolPreferences)==settings,"v1.6 preferences survive application save and restore");
  expect(DeleteFileW(Path(L"tools-v16.txt").c_str())!=FALSE,"v1.6 settings removed from isolated test");
  expect(WriteText(Path(L"tools-v15.txt"),"BZTOOLS 2\n4 1 4294927973 1 0 0 0 0 45\n"
                   "22 0.25 4294957133 0 0 0 0 0 45\n3 0.75 4278233719 0 0 0 0 0 45\n"
                   "9 0.4 4294927973 0 6 0 0 0 45\n6 1 4294927973 0 3 12 2 0 45\n"),
         "v1.5 settings fixture written");
  toolPreferences={}; Settings(false);
  expect(toolPreferences.line.width==9 && toolPreferences.arrow.width==6 &&
         toolPreferences.line.style.pattern==ink::LinePattern::Wave &&
         toolPreferences.arrow.style.start==ink::EndMarker::Circle &&
         toolPreferences.shapes.width==thickness && !toolPreferences.lineSnap &&
         toolPreferences.laserIdleSeconds==2, "v1.5 line and arrow styles migrate independently");
  expect(DeleteFileW(Path(L"tools-v15.txt").c_str())!=FALSE,"v1.5 settings removed from isolated test");
  expect(WriteText(Path(L"tools-v14.txt"),"BZTOOLS 1\n7 0.5 4294927973 1\n22 0.25 4294957133 0\n3 0.75 4278233719 0\n"),
         "legacy tool-settings fixture written");
  toolPreferences={}; Settings(false);
  expect(toolPreferences.pen.width==7 && toolPreferences.pen.pressure && toolPreferences.highlighter.width==22 &&
         toolPreferences.line.width==thickness && toolPreferences.arrow.width==thickness,
         "v1.4 settings migrate while new tools inherit previous shape width");
  toolPreferences={}; tool=Tool::Pencil;
  AppTestContext::expectHidden();
}

static void penPauseAndSnapping() {
  doc.clear(); doc.resetHistory(); sceneDirty=true;
  toolPreferences={}; tool=Tool::Pencil;
  toolPreferences.pen.width=7;
  BeginDraw({10,50}); MoveDraw({20,25}); MoveDraw({50,50});
  const auto pausedAt=penPause.since;
  UpdatePenPause(pausedAt+2999);
  expect(pending.tool==Tool::Pencil && pending.points.size()==3,"no early conversion");
  UpdatePenPause(pausedAt+3000);
  expect(pending.tool==Tool::Line && pending.width==7 && pending.points.size()==2 &&
         ink::distance(pending.points.front(),{10,50})==0 &&
         ink::distance(pending.points.back(),{50,50})==0,"pause preserves both endpoints");
  EndDraw();
  expect(tool==Tool::Pencil && doc.strokes.size()==1 && doc.strokes.front().tool==Tool::Line &&
         doc.undo() && doc.strokes.empty() && doc.redo(), "one undoable line, next stroke is pen");
  BeginDraw({10,80}); MoveDraw({40,70}); EndDraw();
  UpdatePenPause(penPause.since+4000);
  expect(doc.strokes.back().tool==Tool::Pencil,"lifting the pen cancels the pause");
  BeginDraw({30,90}); UpdatePenPause(penPause.since+4000);
  expect(pending.tool==Tool::Pencil,"stationary dot remains ink");
  EndDraw(false);

  tool=Tool::Circle;
  toolPreferences.shapes.width=9; toolPreferences.shapes.opacity=.5f;
  toolPreferences.shapes.style.pattern=ink::LinePattern::DashDot;
  BeginDraw({100,50}); MoveDraw({200,150}); EndDraw();
  ink::Document saved;
  expect(saved.load(doc.serialize()) && saved.strokes.size()==3,"save and reopen styled geometry");
  const auto &circle=saved.strokes.back();
  expect(circle.tool==Tool::Circle && circle.style.pattern==ink::LinePattern::DashDot &&
         circle.width==9 && (circle.color>>24)==128,"shape style reaches the editable drawing");
  tool=Tool::Line;
  BeginDraw({53,51}); MoveDraw({154,54});
  expect(!magnetStart && !magnetEnd && pending.points.front().x==53,"magnetism defaults to off");
  EndDraw(false);
  toolPreferences.lineSnap=true;
  BeginDraw({53,51}); MoveDraw({154,54});
  expect(magnetStart && magnetEnd && ink::distance(pending.points.front(),{50,50})==0 &&
         ink::distance(pending.points.back(),{150,50})<.001,"connect an endpoint to a circle tangent");
  MoveDraw({250,90});
  expect(!magnetEnd && magnetStart,"moving away releases the contact");
  MoveDraw({154,54}); EndDraw();
  expect(!magnetStart && !magnetEnd && doc.strokes.size()==4 &&
         ink::distance(doc.strokes.back().points.back(),{150,50})<.001,"commit exact contact and clear guides");
  BeginDraw({198,100});
  expect(magnetStart && pending.points.front().x==200,"line can also start on a circle");
  EndDraw(false);
  tool=Tool::Pencil; toolPreferences={};
  SlimLayout(); collapsed=false;
  SlimProc(bar,WM_LBUTTONDOWN,0,MAKELPARAM(32,348));
  expect(shapesMenuPending,"first Shapes tap waits for possible double-click");
  SlimProc(bar,WM_CANCELMODE,0,0);
  expect(!shapesMenuPending,"Shapes menu cancellation stops delayed display");
  SlimProc(bar,WM_TIMER,ShapesMenuTimer,0);
  AppTestContext::expectHidden();
}

static void nativeFiles(AppTestContext &context) {
  currentFile = context.drawingPath;
  const std::string serialized = doc.serialize();
  SaveFile(); // Nonempty currentFile deliberately avoids the Save dialog.
  toastLast = status;
  std::string loaded;
  expect(ReadText(context.drawingPath, loaded) && loaded == serialized,
         "quick SaveFile writes editable ink to a Unicode path");
  expect(WriteText(context.textPath, "first\n") &&
             WriteText(context.textPath, "replacement\n") &&
             ReadText(context.textPath, loaded) && loaded == "replacement\n",
         "Unicode text paths support atomic create and replacement");
  HANDLE lock = CreateFileW(context.textPath.c_str(), GENERIC_READ,
                            FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  expect(lock != INVALID_HANDLE_VALUE, "test can lock its own target against replacement");
  const bool replacedLocked = WriteText(context.textPath, "must not replace\n");
  CloseHandle(lock);
  expect(!replacedLocked && ReadText(context.textPath, loaded) &&
             loaded == "replacement\n",
         "failed atomic replacement preserves the original file");
  expect(!WriteText(Path(L"nonexistent-folder\\drawing.bzink"), serialized),
         "unwritable destination reports failure without a dialog");
  AppTestContext::expectHidden();
}

static void nativePng(AppTestContext &context) {
  Bitmap image(320, 200, PixelFormat32bppPARGB);
  expect(image.GetLastStatus() == Ok, "transparent PNG test bitmap is allocated");
  {
    Graphics g(&image);
    g.Clear(Color(0, 0, 0, 0));
    for (const auto &stroke : doc.strokes)
      DrawStroke(g, stroke);
    DrawStroke(g, {Tool::Highlighter, 0x582266CC, 16, {{20, 80}, {140, 80}}});
  }
  expect(SavePng(image, context.pngPath), "native SavePng writes Unicode output path");
  {
    Bitmap readback(context.pngPath.c_str(), FALSE);
    expect(readback.GetLastStatus() == Ok && readback.GetWidth() == 320 &&
               readback.GetHeight() == 200,
           "saved PNG round-trips with correct dimensions");
    Color blank, ink, highlight;
    expect(readback.GetPixel(0, 0, &blank) == Ok && blank.GetA() == 0,
           "PNG keeps the transparent background");
    expect(readback.GetPixel(80, 30, &ink) == Ok && ink.GetA() == 255 &&
               ink.GetB() == 0xCC,
           "PNG contains the committed opaque pen stroke");
    expect(readback.GetPixel(80, 80, &highlight) == Ok &&
               highlight.GetA() >= 87 && highlight.GetA() <= 89,
           "PNG preserves the highlighter's translucent alpha");
  }
  AppTestContext::expectHidden();
}

int main() {
  {
    AppTestContext context;
    drawingAndHistory(context);
    transientLaser();
    nativeFiles(context);
    nativePng(context);
    selectionAndToolSettings();
    styledToolsAndMigration();
    penPauseAndSnapping();
  }
  std::cout << "Hidden-window application drawing/history/persistence/PNG integration passed.\n";
}
