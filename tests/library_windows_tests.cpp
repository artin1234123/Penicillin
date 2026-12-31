#include "../library_win.h"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; std::exit(1); } } while (false)
int main() {
  std::vector<ink::Stroke> drawing{{ink::Tool::Pencil, 0xFF123456, 4, {{12, 14, .4f}, {25, 35, 1}}},
                                  {ink::Tool::Highlighter, 0x55123456, 16, {{14, 10}, {35, 12}}}};
  std::string payload;
  const std::wstring name = L"\u0641\u0644\u0634 \u0648 \u0645\u062a\u0646 / example";
  CHECK(inkLibrary::payload(name, drawing, payload));
  inkLibrary::Entry read;
  CHECK(inkLibrary::parsePayload(payload, read));
  CHECK(read.name == name && read.strokes.size() == 2);
  CHECK(read.strokes[0].points[0].pressure == .4f);
  CHECK(read.strokes[1].color == 0x55123456);
  CHECK(!inkLibrary::payload(L"   ", drawing, payload));
  CHECK(!inkLibrary::payload(L"line\nbreak", drawing, payload));
  CHECK(!inkLibrary::payload(L"empty", {}, payload));
  CHECK(inkLibrary::payload(name, drawing, payload));
  auto invalidDrawing = drawing; invalidDrawing[0].width = 81;
  CHECK(!inkLibrary::payload(name, invalidDrawing, payload));
  CHECK(!inkLibrary::parsePayload(std::string(ink::Document::maxFileBytes + 1025, 'x'), read));
  CHECK(read.name == name && read.strokes.size() == 2);
  for (const auto &bad : {std::string(), std::string("BZLIB 2\n1\na\nBZINK 1\n0\n"),
       std::string("BZLIB 1\n9999\na\n"), std::string("BZLIB 1\n1\n\xff\nBZINK 1\n0\n"), payload + "junk"}) {
    CHECK(!inkLibrary::parsePayload(bad, read)); CHECK(read.name == name && read.strokes.size() == 2);
  }
  wchar_t temp[MAX_PATH]{}; CHECK(GetTempPathW(MAX_PATH, temp) > 0);
  const std::wstring folder = std::wstring(temp) + L"bz-library-test-" + inkLibrary::generatedName();
  std::wstring path, second;
  const bool saved = inkLibrary::saveEntry(folder, name, drawing, &path);
  if (!saved) std::cerr << "Library save Win32 error: " << GetLastError() << '\n';
  CHECK(saved);
  CHECK(inkLibrary::saveEntry(folder, name, drawing, &second));
  CHECK(path != second);
  CHECK(inkLibrary::readEntry(path, read) && read.name == name);
  CHECK(path.find(L"example") == std::wstring::npos);
  unsigned skipped = 0;
  const std::wstring corrupt = folder + L"\\broken.bzstamp";
  HANDLE badFile = CreateFileW(corrupt.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(badFile != INVALID_HANDLE_VALUE);
  DWORD written = 0; CHECK(WriteFile(badFile, "invalid", 7, &written, nullptr)); CloseHandle(badFile);
  const auto items = inkLibrary::listEntries(folder, &skipped);
  CHECK(items.size() == 2 && skipped == 1 && items[0].strokes.empty());
  CHECK(!inkLibrary::saveEntry(path, name, drawing)); // A file cannot be used as a directory.
  CHECK(inkLibrary::readEntry(path, read));
  CHECK(DeleteFileW(path.c_str())); CHECK(DeleteFileW(second.c_str()));
  CHECK(DeleteFileW(corrupt.c_str())); CHECK(RemoveDirectoryW(folder.c_str()));
  std::cout << "Native library Unicode metadata, safe filenames, persistence, and malformed-file tests passed.\n";
}
