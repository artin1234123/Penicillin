#ifndef PENICILLIN_SHORTCUTS_WIN_H
#define PENICILLIN_SHORTCUTS_WIN_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <string>
#include <vector>
#include "shortcuts_core.h"

namespace inkKeys {
struct ActionSpec {
  int id;
  std::wstring label;
  UINT defaultModifiers = 0;
  UINT defaultKey = 0;
};

inline unsigned currentModifiers() {
  unsigned modifiers = 0;
  if (GetKeyState(VK_CONTROL) & 0x8000) modifiers |= modifierControl;
  if (GetKeyState(VK_MENU) & 0x8000) modifiers |= modifierAlt;
  if (GetKeyState(VK_SHIFT) & 0x8000) modifiers |= modifierShift;
  // Windows-key chords must never accidentally match an ordinary local key.
  if ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) modifiers |= 8;
  return modifiers;
}
inline bool textEntryWindow(HWND window) {
  for (HWND at = window; at; at = GetParent(at)) {
    wchar_t name[128]{};
    GetClassNameW(at, name, 128);
    if (_wcsicmp(name,L"Edit") == 0 || _wcsnicmp(name,L"RichEdit",8) == 0 ||
        _wcsicmp(name,L"ComboBox") == 0 || _wcsicmp(name,L"ComboBoxEx32") == 0 ||
        _wcsicmp(name,HOTKEY_CLASSW) == 0) return true;
    if (!(GetWindowLongPtrW(at,GWL_STYLE) & WS_CHILD)) break;
  }
  return false;
}

// Capture ordinary keys exactly, including Enter/Space/Escape, rather than
// letting dialog navigation assign or close before the shortcut is captured.
// Tab and Shift+Tab retain normal keyboard navigation; modified Tab is captured.
inline LRESULT CALLBACK shortcutCaptureProc(HWND window, UINT message, WPARAM w,
                                            LPARAM l, UINT_PTR id, DWORD_PTR) {
  if (message == WM_GETDLGCODE) {
    const MSG *key = reinterpret_cast<const MSG*>(l);
    if (key && key->wParam == VK_TAB && !(currentModifiers() & (modifierControl|modifierAlt)))
      return DLGC_WANTCHARS | DLGC_WANTARROWS;
    return DLGC_WANTALLKEYS;
  }
  if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) {
    const unsigned modifiers = currentModifiers();
    if (w == VK_TAB && !(modifiers & (modifierControl|modifierAlt)))
      return DefSubclassProc(window,message,w,l);
    const Binding binding{modifiers,static_cast<unsigned>(w)};
    if (validBinding(binding) && binding.key) {
      WORD flags = 0;
      if (modifiers & modifierControl) flags |= HOTKEYF_CONTROL;
      if (modifiers & modifierAlt) flags |= HOTKEYF_ALT;
      if (modifiers & modifierShift) flags |= HOTKEYF_SHIFT;
      if (l & (1L<<24)) flags |= HOTKEYF_EXT;
      SendMessageW(window,HKM_SETHOTKEY,MAKEWORD(binding.key,flags),0);
      return 0;
    }
  }
  if (message == WM_NCDESTROY) RemoveWindowSubclass(window,shortcutCaptureProc,id);
  return DefSubclassProc(window,message,w,l);
}
inline bool configureShortcutCapture(HWND control) {
  SendMessageW(control,HKM_SETRULES,0,0);
  return SetWindowSubclass(control,shortcutCaptureProc,1,0) != FALSE;
}

class ShortcutManager {
public:
  ShortcutManager() = default;
  ShortcutManager(const ShortcutManager &) = delete;
  ShortcutManager &operator=(const ShortcutManager &) = delete;
  ~ShortcutManager() { unregisterAll(); }

  // RegisterHotKey delivers each ActionSpec.id unchanged in WM_HOTKEY wParam.
  // Missing actions in an older file use their supplied defaults. Initialization
  // reports malformed settings and unavailable shortcuts, leaving toolbar use
  // unaffected. Defaults are not written over a bad file until an explicit edit.
  bool initialize(HWND owner, std::wstring settingsPath,
                  const std::vector<ActionSpec> &specs) {
    unregisterAll();
    owner_ = owner;
    settingsPath_ = std::move(settingsPath);
    specs_ = specs;
    bindings_.clear();
    for (const auto &spec : specs_)
      bindings_.push_back({spec.id, {spec.defaultModifiers, spec.defaultKey}});
    if (!owner_ || specs_.empty() || !validBindings(bindings_)) {
      report(L"The application's shortcut defaults are invalid.");
      bindings_.clear();
      return false;
    }
    std::wstring warnings;
    std::string file;
    bool exists = false;
    if (!readSettings(file, exists)) {
      warnings = L"Shortcut settings could not be read. Defaults are being used.\n";
    } else if (exists) {
      std::vector<StoredBinding> saved;
      if (!parseBindings(file, saved)) {
        warnings = L"Shortcut settings are invalid. Defaults are being used.\n";
      } else {
        auto merged = bindings_;
        for (auto &item : merged)
          for (const auto &old : saved)
            if (item.id == old.id)
              item.binding = old.binding;
        if (validBindings(merged))
          bindings_ = std::move(merged);
        else
          warnings = L"Saved shortcuts conflict with the current defaults. "
                     L"Defaults are being used.\n";
      }
    }
    const std::wstring unavailable = registerCurrent();
    warnings += unavailable;
    if (!warnings.empty())
      report(warnings + L"\nOpen Shortcuts to change assignments. Toolbar "
                        L"buttons remain available.");
    return warnings.empty();
  }

  void unregisterAll() {
    enabled_ = false;
    for (int id : registered_)
      UnregisterHotKey(owner_, id);
    registered_.clear();
  }

  bool hasLocalBindings() const {
    if (!enabled_ || editor_) return false;
    for (const auto &item : bindings_) if (localBinding(item.binding)) return true;
    return false;
  }

  // Call before TranslateMessage only for the app's active toolbar/panel or
  // drawing surface. This deliberately does not hook keyboard input elsewhere.
  // WM_HOTKEY preserves the caller's existing action and hold-to-straighten path.
  bool translateLocal(const MSG &message, bool activeContext) const {
    if (!enabled_ || editor_ || !activeContext || !owner_ ||
        (message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN) ||
        textEntryWindow(message.hwnd) || textEntryWindow(GetFocus())) return false;
    const Binding pressed{currentModifiers(),static_cast<unsigned>(message.wParam)};
    const int action = localAction(bindings_,pressed);
    if (action < 0) return false;
    if (!(message.lParam & (1L<<30)))
      SendMessageW(owner_,WM_HOTKEY,static_cast<WPARAM>(action),
                   MAKELPARAM(pressed.modifiers,pressed.key));
    return true;
  }

  std::wstring formatFor(int id) const {
    for (const auto &item : bindings_)
      if (item.id == id)
        return format(item.binding)+(localBinding(item.binding)?L" (in Penicillin)":L"");
    return L"Unassigned";
  }
  std::wstring labelFor(int id) const {
    for (const auto &spec : specs_)
      if (spec.id == id)
        return spec.label;
    return L"";
  }
  Binding bindingFor(int id) const {
    for (const auto &item : bindings_)
      if (item.id == id)
        return item.binding;
    return {};
  }

  // Call under the application's existing modal guard. Registration is paused
  // during editing so the hotkey control can receive existing key combinations.
  void showEditor() {
    if (editor_) {
      SetForegroundWindow(editor_);
      return;
    }
    if (!owner_ || bindings_.empty())
      return;
    INITCOMMONCONTROLSEX controls{sizeof(controls),
                                  ICC_HOTKEY_CLASS | ICC_LISTVIEW_CLASSES |
                                      ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc = editorProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"Penicillin.ShortcutEditor.v13";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
      report(L"The shortcut editor could not be opened.");
      return;
    }
    dpi_ = GetDpiForWindow(owner_);
    if (!dpi_)
      dpi_ = 96;
    RECT work{};
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST),
                        &monitor))
      work = monitor.rcWork;
    else
      SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    // Keep Close and Reset reachable on small displays at high Windows scaling.
    const int fitDpi = std::min(
        MulDiv(static_cast<int>(work.right - work.left), 96, 660),
        MulDiv(static_cast<int>(work.bottom - work.top), 96, 530));
    dpi_ = std::min(dpi_, static_cast<UINT>(std::max(48, fitDpi)));
    RECT outer{0, 0, scale(640), scale(478)};
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRectEx(&outer, style, FALSE,
                       WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT);
    const int width = outer.right - outer.left;
    const int height = outer.bottom - outer.top;
    const int x = static_cast<int>(work.left) +
                  std::max(0, (static_cast<int>(work.right - work.left) - width) / 2);
    const int y = static_cast<int>(work.top) +
                  std::max(0, (static_cast<int>(work.bottom - work.top) - height) / 2);
    HWND window = CreateWindowExW(
        WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT | WS_EX_TOPMOST,
        wc.lpszClassName, L"Keyboard shortcuts", style, x, y, width, height,
        owner_, nullptr, instance, this);
    if (!window) {
      report(L"The shortcut editor could not be opened.");
      return;
    }
    unregisterAll();
    const bool ownerWasEnabled = IsWindowEnabled(owner_) != FALSE;
    EnableWindow(owner_, FALSE);
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(list_);
    MSG message{};
    bool quit = false;
    int quitCode = 0;
    while (IsWindow(window)) {
      const BOOL next = GetMessageW(&message, nullptr, 0, 0);
      if (next <= 0) {
        quit = next == 0;
        quitCode = static_cast<int>(message.wParam);
        if (IsWindow(window))
          DestroyWindow(window);
        break;
      }
      if (!IsDialogMessageW(window, &message)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
      }
    }
    if (ownerWasEnabled && IsWindow(owner_))
      EnableWindow(owner_, TRUE);
    if (IsWindow(owner_))
      SetForegroundWindow(owner_);
    if (!quit && IsWindow(owner_)) {
      const std::wstring warning = registerCurrent();
      if (!warning.empty())
        report(warning + L"\nToolbar buttons remain available.");
    }
    if (quit)
      PostQuitMessage(quitCode);
  }

private:
  enum : int { listId = 201, hotkeyId, assignId, clearId, resetId };
  HWND owner_ = nullptr, editor_ = nullptr, list_ = nullptr, hotkey_ = nullptr;
  HWND selectedLabel_ = nullptr;
  HFONT font_ = nullptr;
  UINT dpi_ = 96;
  int selected_ = 0;
  std::wstring settingsPath_;
  std::vector<ActionSpec> specs_;
  std::vector<StoredBinding> bindings_;
  std::vector<int> registered_;
  bool enabled_ = false;

  int scale(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }
  void report(const std::wstring &message) const {
    MessageBoxW(editor_ ? editor_ : owner_, message.c_str(),
                L"Keyboard shortcuts", MB_OK | MB_ICONWARNING | MB_TOPMOST);
  }
  static std::wstring format(Binding b) {
    if (!b.key)
      return L"Unassigned";
    std::wstring result;
    if (b.modifiers & modifierControl)
      result += L"Ctrl+";
    if (b.modifiers & modifierAlt)
      result += L"Alt+";
    if (b.modifiers & modifierShift)
      result += L"Shift+";
    if (b.key >= VK_F1 && b.key <= VK_F24)
      return result + L"F" + std::to_wstring(b.key - VK_F1 + 1);
    const UINT scan = MapVirtualKeyW(b.key, MAPVK_VK_TO_VSC);
    LONG keyData = static_cast<LONG>(scan << 16);
    if ((b.key >= VK_PRIOR && b.key <= VK_DOWN) || b.key == VK_INSERT ||
        b.key == VK_DELETE || b.key == VK_DIVIDE)
      keyData |= (1L << 24);
    wchar_t name[96]{};
    if (scan && GetKeyNameTextW(keyData, name, 96) > 0)
      return result + name;
    return result + L"Key " + std::to_wstring(b.key);
  }
  std::wstring registerCurrent() {
    unregisterAll();
    std::wstring failed;
    for (std::size_t i = 0; i < bindings_.size(); ++i) {
      const auto &item = bindings_[i];
      if (!item.binding.key || localBinding(item.binding))
        continue;
      if (RegisterHotKey(owner_, item.id, item.binding.modifiers | MOD_NOREPEAT,
                         item.binding.key))
        registered_.push_back(item.id);
      else
        failed += specs_[i].label + L": " + format(item.binding) + L"\n";
    }
    enabled_ = true;
    return failed.empty() ? L"" : L"These shortcuts are unavailable:\n" + failed;
  }

  bool readSettings(std::string &text, bool &exists) const {
    exists = false;
    HANDLE file = CreateFileW(settingsPath_.c_str(), GENERIC_READ,
                              FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
      const DWORD error = GetLastError();
      return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    exists = true;
    LARGE_INTEGER bytes{};
    bool ok = GetFileSizeEx(file, &bytes) && bytes.QuadPart >= 0 &&
              bytes.QuadPart <= static_cast<LONGLONG>(maxSettingsBytes);
    if (ok) {
      text.resize(static_cast<std::size_t>(bytes.QuadPart));
      DWORD read = 0;
      ok = ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read,
                    nullptr) && read == text.size();
    }
    CloseHandle(file);
    return ok;
  }
  bool saveSettings(const std::vector<StoredBinding> &items) const {
    static unsigned serial = 0;
    const std::wstring temp =
        settingsPath_ + L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
        std::to_wstring(GetTickCount64()) + L"." + std::to_wstring(++serial) +
        L".tmp";
    const std::string text = serializeBindings(items);
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
      return false;
    DWORD written = 0;
    bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()),
                        &written, nullptr) && written == text.size();
    if (ok)
      ok = FlushFileBuffers(file) != FALSE;
    CloseHandle(file);
    if (ok)
      ok = MoveFileExW(temp.c_str(), settingsPath_.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (!ok)
      DeleteFileW(temp.c_str());
    return ok;
  }
  bool available(Binding b) const {
    if (!b.key || localBinding(b))
      return true;
    // The editor suspends all owned registrations. Pick an id outside the
    // supplied action ids so a caller's action can never be replaced.
    int probe = 0xBFFF;
    while (probe > 0) {
      bool used = false;
      for (const auto &spec : specs_)
        used = used || spec.id == probe;
      if (!used)
        break;
      --probe;
    }
    if (!RegisterHotKey(owner_, probe, b.modifiers | MOD_NOREPEAT, b.key))
      return false;
    UnregisterHotKey(owner_, probe);
    return true;
  }
  void commit(const std::vector<StoredBinding> &next) {
    if (!saveSettings(next)) {
      report(L"The shortcuts could not be saved. Existing assignments have "
             L"been preserved. Check that the app data folder is writable.");
      return;
    }
    bindings_ = next;
    refreshList();
    updateSelection();
  }
  void assign(Binding desired) {
    if (selected_ < 0 || selected_ >= static_cast<int>(bindings_.size()))
      return;
    if (!validBinding(desired)) {
      report(L"Choose a letter, digit, navigation key or F1-F24. "
             L"Ctrl, Alt and Shift may be added; Windows-key shortcuts are not supported.");
      return;
    }
    for (std::size_t i = 0; i < bindings_.size(); ++i)
      if (static_cast<int>(i) != selected_ && desired.key &&
          bindings_[i].binding == desired) {
        report(L"This shortcut is already assigned to " + specs_[i].label +
               L". Clear that assignment first. Existing assignments have "
               L"been preserved.");
        return;
      }
    if (!available(desired)) {
      report(L"Windows or another application is using " + format(desired) +
             L". Choose another shortcut. The previous assignment has been "
             L"preserved.");
      return;
    }
    auto next = bindings_;
    next[static_cast<std::size_t>(selected_)].binding = desired;
    commit(next);
  }
  void resetDefaults() {
    std::vector<StoredBinding> next;
    for (const auto &spec : specs_) {
      Binding b{spec.defaultModifiers, spec.defaultKey};
      if (!available(b)) {
        report(L"Defaults could not be restored because " + format(b) +
               L" is in use. Existing assignments have been preserved.");
        return;
      }
      next.push_back({spec.id, b});
    }
    commit(next);
  }

  HWND child(const wchar_t *type, const wchar_t *text, DWORD style, int x,
             int y, int width, int height, int id) {
    HWND result = CreateWindowExW(
        0, type, text, WS_CHILD | WS_VISIBLE | style, scale(x), scale(y),
        scale(width), scale(height), editor_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
    SendMessageW(result, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    return result;
  }
  void buildEditor() {
    font_ = CreateFontW(-scale(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH, L"Segoe UI");
    child(L"STATIC", L"Select an action, press a shortcut below, then choose Assign.",
          0, 16, 14, 608, 24, 0);
    list_ = child(WC_LISTVIEWW, L"", WS_TABSTOP | WS_BORDER | LVS_REPORT |
                                        LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                   16, 44, 608, 280, listId);
    SendMessageW(list_, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                  LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    LVCOLUMNW column{};
    column.mask = LVCF_TEXT | LVCF_WIDTH;
    column.pszText = const_cast<wchar_t *>(L"Action");
    column.cx = scale(310);
    SendMessageW(list_, LVM_INSERTCOLUMNW, 0, reinterpret_cast<LPARAM>(&column));
    column.pszText = const_cast<wchar_t *>(L"Shortcut");
    column.cx = scale(270);
    SendMessageW(list_, LVM_INSERTCOLUMNW, 1, reinterpret_cast<LPARAM>(&column));
    selectedLabel_ = child(L"STATIC", L"", 0, 16, 338, 608, 22, 0);
    hotkey_ = child(HOTKEY_CLASSW, L"", WS_TABSTOP | WS_BORDER,
                     16, 366, 308, 29, hotkeyId);
    configureShortcutCapture(hotkey_);
    child(L"BUTTON", L"Assign", WS_TABSTOP | BS_DEFPUSHBUTTON,
          336, 366, 136, 29, assignId);
    child(L"BUTTON", L"Clear shortcut", WS_TABSTOP,
          484, 366, 140, 29, clearId);
    child(L"STATIC", L"Single keys / Shift work in Penicillin. Ctrl/Alt and F1-F24 work globally.\n"
                      L"Tab moves between controls. Changes are saved immediately.",
          0, 16, 402, 608, 34, 0);
    child(L"BUTTON", L"Reset defaults", WS_TABSTOP,
          16, 438, 150, 28, resetId);
    child(L"BUTTON", L"Close", WS_TABSTOP,
          504, 438, 120, 28, IDCANCEL);
    selected_ = 0;
    refreshList();
    updateSelection();
  }
  void refreshList() {
    SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list_, LVM_DELETEALLITEMS, 0, 0);
    for (std::size_t i = 0; i < specs_.size(); ++i) {
      LVITEMW row{};
      row.mask = LVIF_TEXT | LVIF_STATE;
      row.iItem = static_cast<int>(i);
      row.pszText = const_cast<wchar_t *>(specs_[i].label.c_str());
      row.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
      row.state = static_cast<int>(i) == selected_
                      ? LVIS_SELECTED | LVIS_FOCUSED
                      : 0;
      SendMessageW(list_, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&row));
      const std::wstring text = formatFor(specs_[i].id);
      row.iSubItem = 1;
      row.pszText = const_cast<wchar_t *>(text.c_str());
      SendMessageW(list_, LVM_SETITEMTEXTW, i, reinterpret_cast<LPARAM>(&row));
    }
    SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list_, nullptr, TRUE);
  }
  void updateSelection() {
    if (selected_ < 0 || selected_ >= static_cast<int>(bindings_.size()))
      return;
    const auto i = static_cast<std::size_t>(selected_);
    SetWindowTextW(selectedLabel_, specs_[i].label.c_str());
    const Binding b = bindings_[i].binding;
    WORD flags = 0;
    if (b.modifiers & modifierControl)
      flags |= HOTKEYF_CONTROL;
    if (b.modifiers & modifierAlt)
      flags |= HOTKEYF_ALT;
    if (b.modifiers & modifierShift)
      flags |= HOTKEYF_SHIFT;
    SendMessageW(hotkey_, HKM_SETHOTKEY, MAKEWORD(b.key, flags), 0);
  }
  static LRESULT CALLBACK editorProc(HWND window, UINT message, WPARAM w,
                                     LPARAM l) {
    auto self = reinterpret_cast<ShortcutManager *>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
      const auto create = reinterpret_cast<CREATESTRUCTW *>(l);
      self = static_cast<ShortcutManager *>(create->lpCreateParams);
      self->editor_ = window;
      SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
      return DefWindowProcW(window, message, w, l);
    switch (message) {
    case WM_CREATE:
      self->buildEditor();
      return 0;
    case WM_COMMAND:
      switch (LOWORD(w)) {
      case IDOK:
      case assignId: {
        const WORD value = static_cast<WORD>(
            SendMessageW(self->hotkey_, HKM_GETHOTKEY, 0, 0));
        const BYTE flags = HIBYTE(value);
        unsigned modifiers = 0;
        if (flags & HOTKEYF_CONTROL)
          modifiers |= modifierControl;
        if (flags & HOTKEYF_ALT)
          modifiers |= modifierAlt;
        if (flags & HOTKEYF_SHIFT)
          modifiers |= modifierShift;
        self->assign({modifiers, LOBYTE(value)});
        return 0;
      }
      case clearId:
        self->assign({});
        return 0;
      case resetId:
        self->resetDefaults();
        return 0;
      case IDCANCEL:
        DestroyWindow(window);
        return 0;
      }
      break;
    case WM_NOTIFY: {
      const auto header = reinterpret_cast<NMHDR *>(l);
      if (header->idFrom == listId && header->code == LVN_ITEMCHANGED) {
        const auto change = reinterpret_cast<NMLISTVIEW *>(l);
        if ((change->uNewState & LVIS_SELECTED) && change->iItem >= 0) {
          self->selected_ = change->iItem;
          self->updateSelection();
        }
      }
      return 0;
    }
    case WM_CLOSE:
      DestroyWindow(window);
      return 0;
    case WM_NCDESTROY:
      if (self->font_)
        DeleteObject(self->font_);
      self->font_ = nullptr;
      self->editor_ = self->list_ = self->hotkey_ = self->selectedLabel_ = nullptr;
      SetWindowLongPtrW(window, GWLP_USERDATA, 0);
      break;
    }
    return DefWindowProcW(window, message, w, l);
  }
};
} // namespace inkKeys
#endif
