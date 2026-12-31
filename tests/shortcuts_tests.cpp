#include "../shortcuts_core.h"
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef UNICODE
#define UNICODE
#endif
#include "../shortcuts_win.h"
#endif

static void require(bool value, const char *message) {
  if (!value) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}
#ifdef _WIN32
static int localDispatchCount=0, lastLocalAction=-1;
static LPARAM lastLocalChord=0;
static LRESULT CALLBACK localOwnerProc(HWND window,UINT message,WPARAM w,LPARAM l) {
  if (message==WM_HOTKEY) {
    ++localDispatchCount; lastLocalAction=static_cast<int>(w); lastLocalChord=l;
    return 0;
  }
  return DefWindowProcW(window,message,w,l);
}
static void nativeLocalBindings() {
  using namespace inkKeys;
  WNDCLASSW wc{}; wc.lpfnWndProc=localOwnerProc; wc.hInstance=GetModuleHandleW(nullptr);
  wc.lpszClassName=L"Penicillin.HiddenShortcutTest";
  require(RegisterClassW(&wc)!=0,"hidden local shortcut class registers");
  HWND owner=CreateWindowExW(0,wc.lpszClassName,L"Hidden shortcut test",0,0,0,0,0,
                            HWND_MESSAGE,nullptr,wc.hInstance,nullptr);
  HWND edit=CreateWindowExW(0,L"EDIT",L"",WS_CHILD,0,0,100,20,owner,nullptr,wc.hInstance,nullptr);
  HWND combo=CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|CBS_DROPDOWN,0,0,100,80,
                            owner,nullptr,wc.hInstance,nullptr);
  require(owner && edit && combo,"hidden owner and text controls created");
  wchar_t folder[MAX_PATH]{},path[MAX_PATH]{};
  require(GetTempPathW(MAX_PATH,folder)>0 && GetTempFileNameW(folder,L"pkl",0,path),
          "isolated local shortcut settings created");
  const std::string saved="BZKEYS 1\n2 0 69\n1 4 80\n3 0 46\n";
  HANDLE file=CreateFileW(path,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  DWORD bytes=0;
  require(file!=INVALID_HANDLE_VALUE && WriteFile(file,saved.data(),static_cast<DWORD>(saved.size()),&bytes,nullptr) &&
          bytes==saved.size(),"plain bindings written using the existing file version");
  CloseHandle(file);
  BYTE previousKeys[256]{},keys[256]{};
  require(GetKeyboardState(previousKeys)!=FALSE,"thread keyboard state saved");
  require(SetKeyboardState(keys)!=FALSE,"test thread starts without modifiers");
  {
    ShortcutManager manager;
    MSG key{}; key.hwnd=owner; key.message=WM_KEYDOWN; key.wParam='E';
    require(!manager.hasLocalBindings() && !manager.translateLocal(key,true),
            "uninitialized/no-hotkeys manager never handles local input");
    require(manager.initialize(owner,path,{{2,L"Eraser"},{1,L"Pen"},{3,L"Clear"}}),
            "saved local bindings initialize without global registrations");
    require(manager.hasLocalBindings() && manager.bindingFor(2)==Binding{0,'E'},
            "plain E is restored as an active local shortcut");
    require(manager.formatFor(2)==L"E (in Penicillin)","local shortcut scope is visible");
    require(!UnregisterHotKey(owner,2),"plain E was never registered globally");
    require(!manager.translateLocal(key,false) && localDispatchCount==0,
            "typing in an inactive context is not consumed");
    require(manager.translateLocal(key,true) && localDispatchCount==1 && lastLocalAction==2 &&
            LOWORD(lastLocalChord)==0 && HIWORD(lastLocalChord)=='E',
            "plain E routes once through the existing hotkey action path");
    key.lParam=1L<<30;
    require(manager.translateLocal(key,true) && localDispatchCount==1,"autorepeat is consumed without repeating actions");
    key.lParam=0; key.message=WM_KEYUP;
    require(!manager.translateLocal(key,true) && localDispatchCount==1,"key release never fires an action");
    key.message=WM_KEYDOWN;
    for (HWND text : {edit,combo}) {
      key.hwnd=text;
      require(!manager.translateLocal(key,true),"text-entry controls do not trigger drawing shortcuts");
    }
    key.hwnd=owner;
    for (unsigned modifier : {VK_CONTROL,VK_MENU,VK_SHIFT,VK_LWIN}) {
      keys[modifier]=0x80; require(SetKeyboardState(keys)!=FALSE,"test modifier applied");
      require(!manager.translateLocal(key,true),"extra modifier cannot accidentally trigger plain E");
      keys[modifier]=0;
    }
    keys[VK_SHIFT]=0x80; require(SetKeyboardState(keys)!=FALSE,"Shift applied");
    key.wParam='P';
    require(manager.translateLocal(key,true) && lastLocalAction==1 && LOWORD(lastLocalChord)==modifierShift,
            "Shift-only local binding matches exactly");
    keys[VK_SHIFT]=0; require(SetKeyboardState(keys)!=FALSE,"modifiers cleared");
    key.wParam=VK_DELETE;
    require(manager.translateLocal(key,true) && lastLocalAction==3,"plain navigation key routes its unchanged action id");
    manager.unregisterAll();
    require(!manager.hasLocalBindings() && !manager.translateLocal(key,true),
            "unregisterAll also pauses local shortcuts during editing and shutdown");
    require(manager.initialize(owner,path,{{2,L"Eraser"},{1,L"Pen"},{3,L"Clear"}}) &&
            manager.bindingFor(2)==Binding{0,'E'},"local shortcuts survive reload");

    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_HOTKEY_CLASS};
    require(InitCommonControlsEx(&controls)!=FALSE,"native hotkey capture control initializes");
    HWND capture=CreateWindowExW(0,HOTKEY_CLASSW,L"",WS_CHILD,0,0,200,30,owner,nullptr,wc.hInstance,nullptr);
    require(capture && configureShortcutCapture(capture),"plain-key capture subclass installs");
    const unsigned singleKeys[] = {'E', VK_RETURN, VK_ESCAPE, VK_SPACE};
    for (unsigned keyCode : singleKeys) {
      MSG captured{}; captured.hwnd=capture; captured.message=WM_KEYDOWN; captured.wParam=keyCode;
      require(SendMessageW(capture,WM_GETDLGCODE,keyCode,reinterpret_cast<LPARAM>(&captured)) & DLGC_WANTALLKEYS,
              "capture handles the key before dialog Assign/Close navigation");
      SendMessageW(capture,WM_KEYDOWN,keyCode,0);
      SendMessageW(capture,WM_KEYUP,keyCode,1L<<30);
      const auto value=static_cast<WORD>(SendMessageW(capture,HKM_GETHOTKEY,0,0));
      require(LOBYTE(value)==keyCode && HIBYTE(value)==0,"editor captures a single key without adding Ctrl/Alt");
    }
    keys[VK_SHIFT] = 0x80;
    require(SetKeyboardState(keys) != FALSE, "Shift applied for shortcut recording");
    SendMessageW(capture, WM_KEYDOWN, VK_SHIFT, 0);
    SendMessageW(capture, WM_KEYDOWN, 'E', 0);
    SendMessageW(capture, WM_KEYUP, 'E', 1L << 30);
    keys[VK_SHIFT] = 0;
    require(SetKeyboardState(keys) != FALSE, "Shift released after shortcut recording");
    SendMessageW(capture, WM_KEYUP, VK_SHIFT, 1L << 30);
    require(SendMessageW(capture, HKM_GETHOTKEY, 0, 0) == MAKEWORD('E', HOTKEYF_SHIFT),
            "releasing Shift keeps the recorded Shift-only shortcut");
    keys[VK_CONTROL] = keys[VK_MENU] = 0x80;
    require(SetKeyboardState(keys) != FALSE, "Ctrl+Alt applied for shortcut recording");
    SendMessageW(capture, WM_KEYDOWN, VK_CONTROL, 0);
    SendMessageW(capture, WM_SYSKEYDOWN, VK_MENU, 0);
    SendMessageW(capture, WM_SYSKEYDOWN, '3', 0);
    SendMessageW(capture, WM_SYSKEYUP, '3', 1L << 30);
    keys[VK_CONTROL] = keys[VK_MENU] = 0;
    require(SetKeyboardState(keys) != FALSE, "Ctrl+Alt released after shortcut recording");
    SendMessageW(capture, WM_SYSKEYUP, VK_MENU, 1L << 30);
    SendMessageW(capture, WM_KEYUP, VK_CONTROL, 1L << 30);
    require(SendMessageW(capture, HKM_GETHOTKEY, 0, 0) == MAKEWORD('3', HOTKEYF_CONTROL | HOTKEYF_ALT),
            "the existing Ctrl+Alt+3 shortcut remains recordable");
    MSG tab{}; tab.message=WM_KEYDOWN; tab.wParam=VK_TAB;
    require(!(SendMessageW(capture,WM_GETDLGCODE,VK_TAB,reinterpret_cast<LPARAM>(&tab)) & DLGC_WANTALLKEYS),
            "Tab remains available for navigating the editor");
    key.hwnd=capture; key.wParam='E';
    require(!manager.translateLocal(key,true),"capture control cannot fire the binding it is editing");
    DestroyWindow(capture);
  }
  require(SetKeyboardState(previousKeys)!=FALSE,"thread keyboard state restored");
  require(DeleteFileW(path)!=FALSE,"isolated local settings removed");
  DestroyWindow(owner);
  UnregisterClassW(wc.lpszClassName,wc.hInstance);
  std::cout << "Local shortcut routing/capture/scope/repeat tests passed.\n";
}
static void writeSettingsFile(const wchar_t *path, const std::string &text) {
  HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  require(file != INVALID_HANDLE_VALUE, "native temporary settings file opens");
  DWORD written = 0;
  const bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()),
                            &written, nullptr) && written == text.size();
  CloseHandle(file);
  require(ok, "native temporary settings file written");
}
static void nativeSmoke() {
  using namespace inkKeys;
  HWND owner = CreateWindowExW(0, L"STATIC", L"Shortcut test owner", 0,
                                0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                GetModuleHandleW(nullptr), nullptr);
  HWND competitor = CreateWindowExW(0, L"STATIC", L"Shortcut test competitor", 0,
                                     0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                     GetModuleHandleW(nullptr), nullptr);
  require(owner && competitor, "native message-only windows created");
  const Binding chord{modifierControl | modifierAlt | modifierShift, VK_F24};
  // Do not disrupt any application that happens to use this uncommon shortcut.
  if (!RegisterHotKey(competitor, 24, chord.modifiers | MOD_NOREPEAT, chord.key)) {
    std::cout << "Native shortcut registration smoke skipped: registration unavailable (Win32 error "
              << GetLastError() << ").\n";
    DestroyWindow(owner);
    DestroyWindow(competitor);
    return;
  }
  UnregisterHotKey(competitor, 24);
  wchar_t folder[MAX_PATH]{}, path[MAX_PATH]{};
  require(GetTempPathW(MAX_PATH, folder) > 0, "native temporary folder available");
  require(GetTempFileNameW(folder, L"bzk", 0, path) != 0,
          "native unique temporary file allocated");
  const std::vector<ActionSpec> specs = {{24, L"Save", 0, 0}, {25, L"Open", 0, 0}};
  writeSettingsFile(path, serializeBindings({{24, chord}, {25, {}}}));
  {
    ShortcutManager manager;
    require(manager.initialize(owner, path, specs), "native settings load and register");
    require(manager.bindingFor(24) == chord && manager.bindingFor(25) == Binding{},
            "native action ids and cleared binding restored");
    require(manager.formatFor(24) == L"Ctrl+Alt+Shift+F24" &&
                manager.labelFor(24) == L"Save",
            "native shortcut display matches saved binding");
    require(!RegisterHotKey(competitor, 24, chord.modifiers | MOD_NOREPEAT, chord.key),
            "native manager owns saved global chord");
    manager.unregisterAll();
    require(RegisterHotKey(competitor, 24, chord.modifiers | MOD_NOREPEAT, chord.key),
            "native unregister releases global chord");
    UnregisterHotKey(competitor, 24);
    writeSettingsFile(path, serializeBindings({{24, {}}, {25, {}}}));
    require(manager.initialize(owner, path, specs), "native cleared settings reload");
    require(manager.bindingFor(24) == Binding{}, "cleared assignment stays cleared");
    require(RegisterHotKey(competitor, 24, chord.modifiers | MOD_NOREPEAT, chord.key),
            "cleared setting leaves shortcut available");
    UnregisterHotKey(competitor, 24);
    require(DeleteFileW(path) != FALSE, "native temporary file deleted");
    const std::vector<ActionSpec> defaults = {
        {24, L"Save", chord.modifiers, chord.key}, {25, L"Open", 0, 0}};
    require(manager.initialize(owner, path, defaults), "missing file uses supplied defaults");
    require(manager.bindingFor(24) == chord, "supplied default is active");
  }
  require(RegisterHotKey(competitor, 24, chord.modifiers | MOD_NOREPEAT, chord.key),
          "manager destructor releases registrations");
  UnregisterHotKey(competitor, 24);
  DestroyWindow(owner);
  DestroyWindow(competitor);
  std::cout << "Native hidden-window shortcut registration/settings smoke passed.\n";
}
#endif
int main() {
  using namespace inkKeys;
  require(validBinding({}), "unassigned is allowed");
  require(validBinding({modifierControl | modifierAlt, '1'}), "legacy shortcut");
  require(validBinding({modifierControl | modifierShift, 'S'}), "Ctrl Shift S");
  require(validBinding({0, 0x70}) && validBinding({modifierShift, 0x87}),
          "function keys work without Ctrl or Alt");
  require(validBinding({0, 'E'}) && validBinding({0, '3'}) &&
              validBinding({modifierShift, 'A'}) && validBinding({0, 0x20}) &&
              validBinding({0, 0x25}),
          "single ordinary keys and Shift-only bindings are accepted");
  require(localBinding({0,'E'}) && localBinding({modifierShift,'E'}) &&
              !localBinding({modifierControl,'E'}) && !localBinding({modifierAlt,'E'}) &&
              !localBinding({0,0x70}) && !localBinding({modifierShift,0x87}) && !localBinding({}),
          "new local keys stay separate from legacy global chords and function keys");
  require(!validBinding({modifierControl, 0x10}) &&
              !validBinding({modifierAlt, 0x01}) && !validBinding({8, 'A'}) &&
              !validBinding({modifierControl, 0}),
          "modifier-only, mouse, unsupported modifiers and missing key rejected");
  std::vector<StoredBinding> sample = {
      {0, {modifierControl | modifierAlt, '0'}},
      {1, {modifierControl | modifierAlt, '1'}},
      {24, {modifierControl, 'S'}}, {25, {}}, {26, {0, 0x74}},
      {2,{0,'E'}},{13,{modifierShift,'E'}}};
  std::vector<StoredBinding> parsed;
  require(parseBindings(serializeBindings(sample), parsed), "round trip parses");
  require(parsed.size() == sample.size(), "round trip length");
  for (std::size_t i = 0; i < parsed.size(); ++i)
    require(parsed[i].id == sample[i].id && parsed[i].binding == sample[i].binding,
            "round trip preserves action ids and cleared assignments");
  const std::vector<std::string> invalid = {
      "", "BZKEYS 2\n", "WRONG 1\n", "BZKEYS 1\n0 6\n",
      "BZKEYS 1\n0 6 65 garbage", "BZKEYS 1\n-1 6 65\n",
      "BZKEYS 1\n49152 6 65\n", "BZKEYS 1\n0 -1 65\n",
      "BZKEYS 1\n0 6 256\n", "BZKEYS 1\n0 6 -1\n",
      "BZKEYS 1\n0 6 65\n0 6 66\n", "BZKEYS 1\n0 6 65\n1 6 65\n",
      "BZKEYS 1\n0 0 16\n", "BZKEYS 1\n0 4 1\n",
      "BZKEYS 1\n0 0 69\n1 0 69\n",
      "BZKEYS 1\n0 6 65\n1 6 999999999999999999999999999\n"};
  for (const auto &text : invalid) {
    parsed = sample;
    require(!parseBindings(text, parsed), "malformed input is rejected");
    require(serializeBindings(parsed) == serializeBindings(sample),
            "failed import preserves previous assignments");
  }
  require(parseBindings("BZKEYS 1\n0 0 0\n1 0 0\n", parsed),
          "multiple unassigned actions are not duplicates");
  require(localAction(sample,{0,'E'})==2 && localAction(sample,{modifierShift,'E'})==13 &&
          localAction(sample,{modifierControl,'E'})==-1 && localAction(sample,{0,'Q'})==-1,
          "local action lookup preserves exact chords and original action ids");
  require(!parseBindings(std::string(maxSettingsBytes + 1, ' '), parsed),
          "oversized settings rejected");
  std::string many = "BZKEYS 1\n";
  for (int i = 0; i < 257; ++i)
    many += std::to_string(i) + " 0 0\n";
  require(!parseBindings(many, parsed), "excessive record count rejected");
  std::cout << "Shortcut validation and persistence tests passed.\n";
#ifdef _WIN32
  nativeLocalBindings();
  nativeSmoke();
#endif
}
