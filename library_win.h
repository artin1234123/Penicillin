#ifndef PENICILLIN_LIBRARY_WIN_H
#define PENICILLIN_LIBRARY_WIN_H
#include "tool_settings_win.h"
#include "ink_render.h"
#include <objbase.h>
#include <cwctype>
#include <vector>

namespace inkLibrary {
struct Entry {
  std::wstring name, path;
  std::vector<ink::Stroke> strokes;
};
inline bool validName(const std::wstring &name) {
  if (name.empty() || name.size() > 120) return false;
  bool visible = false;
  for (wchar_t c : name) { if (c < 32 || c == 127) return false; if (!iswspace(c)) visible = true; }
  return visible;
}
inline bool utf8(const std::wstring &wide, std::string &text) {
  const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
  if (size <= 0) return false;
  text.resize(static_cast<std::size_t>(size));
  return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), &text[0], size, nullptr, nullptr) == size;
}
inline bool fromUtf8(const std::string &text, std::wstring &wide) {
  const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
  if (size <= 0) return false;
  wide.resize(static_cast<std::size_t>(size));
  return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), &wide[0], size) == size;
}
inline bool payload(const std::wstring &name, const std::vector<ink::Stroke> &strokes, std::string &result) {
  if (!validName(name) || strokes.empty() || strokes.size() > ink::Document::maxStrokes) return false;
  std::size_t count = 0;
  for (const auto &stroke : strokes) {
    if (stroke.points.size() > ink::Document::maxPoints - count) return false;
    count += stroke.points.size();
  }
  std::string encoded;
  if (!utf8(name, encoded)) return false;
  ink::Document document; document.strokes = strokes;
  const std::string drawing = document.serialize();
  ink::Document checked;
  if (!checked.load(drawing)) return false;
  result = "BZLIB 1\n" + std::to_string(encoded.size()) + "\n" + encoded + "\n" + drawing;
  return true;
}
inline bool parsePayload(const std::string &text, Entry &result) {
  if (text.size() > ink::Document::maxFileBytes + 1024 || text.compare(0, 8, "BZLIB 1\n") != 0) return false;
  const auto end = text.find('\n', 8);
  if (end == std::string::npos || end == 8 || end - 8 > 4) return false;
  std::size_t bytes = 0;
  for (std::size_t i = 8; i < end; ++i) {
    if (text[i] < '0' || text[i] > '9') return false;
    bytes = bytes * 10 + static_cast<std::size_t>(text[i] - '0');
  }
  const auto start = end + 1;
  if (!bytes || bytes > 480 || bytes >= text.size() - start || text[start + bytes] != '\n') return false;
  Entry next;
  if (!fromUtf8(text.substr(start, bytes), next.name) || !validName(next.name)) return false;
  ink::Document document;
  if (!document.load(text.substr(start + bytes + 1)) || document.strokes.empty()) return false;
  next.strokes = std::move(document.strokes);
  next.path = result.path;
  result = std::move(next);
  return true;
}
inline bool readEntry(const std::wstring &path, Entry &result) {
  const DWORD attrs = GetFileAttributesW(path.c_str());
  if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return false;
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER size{};
  bool ok = GetFileSizeEx(file, &size) && size.QuadPart > 0 &&
            size.QuadPart <= static_cast<LONGLONG>(ink::Document::maxFileBytes + 1024);
  std::string text;
  if (ok) {
    text.resize(static_cast<std::size_t>(size.QuadPart));
    DWORD read = 0;
    ok = ReadFile(file, &text[0], static_cast<DWORD>(text.size()), &read, nullptr) && read == text.size();
  }
  CloseHandle(file);
  Entry next; next.path = path;
  if (!ok || !parsePayload(text, next)) return false;
  result = std::move(next);
  return true;
}
inline std::wstring generatedName() {
  GUID guid{};
  if (FAILED(CoCreateGuid(&guid))) return {};
  wchar_t text[40]{};
  if (!StringFromGUID2(guid, text, 40)) return {};
  return L"item-" + std::wstring(text + 1, text + 37) + L".bzstamp";
}
inline bool saveEntry(const std::wstring &directory, const std::wstring &name,
                      const std::vector<ink::Stroke> &strokes, std::wstring *createdPath = nullptr) {
  std::string text;
  if (!payload(name, strokes, text)) return false;
  if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
  const DWORD attrs = GetFileAttributesW(directory.c_str());
  if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY)) return false;
  const auto filename = generatedName();
  if (filename.empty()) return false;
  const auto path = directory + L"\\" + filename;
  const auto temporary = path + L".tmp";
  HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  DWORD written = 0;
  bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size() && FlushFileBuffers(file);
  CloseHandle(file);
  if (ok) ok = MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE;
  if (!ok) DeleteFileW(temporary.c_str());
  if (ok && createdPath) *createdPath = path;
  return ok;
}
inline std::vector<Entry> listEntries(const std::wstring &directory, unsigned *skipped = nullptr) {
  std::vector<Entry> items;
  if (skipped) *skipped = 0;
  WIN32_FIND_DATAW data{};
  HANDLE find = FindFirstFileW((directory + L"\\*.bzstamp").c_str(), &data);
  if (find == INVALID_HANDLE_VALUE) return items;
  unsigned examined = 0;
  do {
    if (++examined > 500) { if (skipped) ++*skipped; break; }
    Entry entry;
    if (!(data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
        readEntry(directory + L"\\" + data.cFileName, entry)) {
      // Keep only names/paths in the list; load one thumbnail at a time.
      std::vector<ink::Stroke>().swap(entry.strokes);
      items.push_back(std::move(entry));
    }
    else if (skipped) ++*skipped;
  } while (FindNextFileW(find, &data));
  FindClose(find);
  std::sort(items.begin(), items.end(), [](const Entry &a, const Entry &b) { return a.name < b.name; });
  return items;
}
class NamePrompt final : public inkDialog::Modal {
public:
  std::wstring name;
private:
  void build() override {
    control(L"STATIC", L"Name this reusable drawing", 0, 18, 16, 384, 24, 0);
    HWND edit = control(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 18, 48, 384, 30, 501);
    SendMessageW(edit, EM_SETLIMITTEXT, 120, 0);
    control(L"BUTTON", L"Save", WS_TABSTOP | BS_DEFPUSHBUTTON, 204, 100, 94, 32, IDOK);
    control(L"BUTTON", L"Cancel", WS_TABSTOP, 308, 100, 94, 32, IDCANCEL);
  }
  LRESULT handle(UINT message, WPARAM w, LPARAM l) override {
    if (message == WM_COMMAND && LOWORD(w) == IDOK) {
      wchar_t text[121]{}; GetDlgItemTextW(window, 501, text, 121); name = text;
      if (!validName(name)) { report(L"Enter a name of 1 to 120 characters."); return 0; }
      finish(true); return 0;
    }
    return Modal::handle(message, w, l);
  }
};
class LibraryDialog final : public inkDialog::Modal {
public:
  std::vector<Entry> entries;
  std::vector<ink::Stroke> insertion;
  unsigned skipped = 0;
private:
  int selected = 0;
  Entry previewEntry;
  bool loadSelected() {
    previewEntry = {};
    return selected >= 0 && selected < static_cast<int>(entries.size()) &&
           readEntry(entries[static_cast<std::size_t>(selected)].path, previewEntry);
  }
  void build() override {
    control(L"STATIC", L"Saved drawings", 0, 18, 14, 260, 24, 0);
    HWND list = control(L"LISTBOX", L"", WS_TABSTOP | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                        18, 44, 264, 300, 510);
    for (const auto &entry : entries) SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(entry.name.c_str()));
    if (!entries.empty()) { SendMessageW(list, LB_SETCURSEL, 0, 0); loadSelected(); }
    control(L"STATIC", L"Preview", 0, 302, 14, 270, 24, 0);
    std::wstring status = entries.empty() ? L"Select some ink, then save it to your library." :
                         skipped ? L"Unreadable or excess items were skipped (500-file limit)." : L"Choose a drawing and insert a copy.";
    control(L"STATIC", status.c_str(), 0, 18, 358, 594, 32, 0);
    HWND insert = control(L"BUTTON", L"Insert", WS_TABSTOP | BS_DEFPUSHBUTTON, 408, 398, 94, 32, IDOK);
    EnableWindow(insert, !entries.empty());
    control(L"BUTTON", L"Close", WS_TABSTOP, 512, 398, 94, 32, IDCANCEL);
  }
  void preview() {
    PAINTSTRUCT ps; HDC dc = BeginPaint(window, &ps);
    {
      Gdiplus::Graphics g(dc);
      const float x = static_cast<float>(scale(302)), y = static_cast<float>(scale(44));
      const float w = static_cast<float>(scale(304)), h = static_cast<float>(scale(300));
      Gdiplus::SolidBrush background(Gdiplus::Color(255, 245, 247, 250));
      g.FillRectangle(&background, x, y, w, h);
      if (!previewEntry.strokes.empty()) {
        const auto &strokes = previewEntry.strokes;
        float left = 1000000, top = 1000000, right = -1000000, bottom = -1000000;
        for (const auto &stroke : strokes) {
          const auto bounds = ink::bounds(stroke);
          const float pad = stroke.width / 2 + 3;
          left = std::min(left, bounds.left - pad); top = std::min(top, bounds.top - pad);
          right = std::max(right, bounds.right + pad); bottom = std::max(bottom, bounds.bottom + pad);
        }
        const float factor = std::min((w - scale(24)) / std::max(1.f, right - left),
                                      (h - scale(24)) / std::max(1.f, bottom - top));
        const float offsetX = x + (w - (right - left) * factor) / 2 - left * factor;
        const float offsetY = y + (h - (bottom - top) * factor) / 2 - top * factor;
        g.SetClip(Gdiplus::RectF(x, y, w, h));
        Gdiplus::Matrix transform(factor, 0, 0, factor, offsetX, offsetY); g.SetTransform(&transform);
        for (const auto &stroke : strokes) inkRender::DrawStroke(g, stroke);
      }
    }
    EndPaint(window, &ps);
  }
  LRESULT handle(UINT message, WPARAM w, LPARAM l) override {
    if (message == WM_PAINT) { preview(); return 0; }
    if (message == WM_COMMAND) {
      if (LOWORD(w) == 510 && HIWORD(w) == LBN_SELCHANGE) {
        selected = static_cast<int>(SendDlgItemMessageW(window, 510, LB_GETCURSEL, 0, 0));
        loadSelected();
        InvalidateRect(window, nullptr, TRUE); return 0;
      }
      if (LOWORD(w) == IDOK || (LOWORD(w) == 510 && HIWORD(w) == LBN_DBLCLK)) {
        if (loadSelected()) { insertion = previewEntry.strokes; finish(true); }
        else report(L"This saved drawing could not be read. Select another item.");
        return 0;
      }
    }
    return Modal::handle(message, w, l);
  }
};
inline bool SaveSelection(HWND owner, HINSTANCE instance, UINT dpi, const std::wstring &directory,
                           const std::vector<ink::Stroke> &strokes) {
  if (strokes.empty()) { MessageBoxW(owner, L"Select some ink first.", L"Drawing library", MB_OK); return false; }
  NamePrompt prompt;
  if (!prompt.run(owner, instance, dpi, L"Save to drawing library", 420, 152)) return false;
  if (!saveEntry(directory, prompt.name, strokes)) {
    MessageBoxW(owner, L"The drawing could not be saved. Check the library folder and drawing limits.", L"Drawing library", MB_OK | MB_ICONWARNING);
    return false;
  }
  return true;
}
inline bool ShowLibrary(HWND owner, HINSTANCE instance, UINT dpi, const std::wstring &directory,
                         std::vector<ink::Stroke> &insertion) {
  LibraryDialog dialog;
  dialog.entries = listEntries(directory, &dialog.skipped);
  if (!dialog.run(owner, instance, dpi, L"Drawing library", 624, 448)) return false;
  insertion = std::move(dialog.insertion);
  return true;
}
} // namespace inkLibrary
#endif
