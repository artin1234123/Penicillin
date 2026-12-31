#pragma once
#include <windows.h>
#include <cwchar>
#include <cwctype>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>
#include <algorithm>

namespace penicillinProfile {

inline constexpr const wchar_t *DefaultMutex = L"Local\\Penicillin.SingleInstance.v1";
// Retained so an older default-profile app cannot write during migration or
// launch beside the new default-profile session.
inline constexpr const wchar_t *LegacyMutex = L"Local\\bzinibzbzini.SingleInstance.v1";
inline constexpr const wchar_t *LegacyDirectory = L"bzinibzbzini";

// Callers resolve relative paths with GetFullPathNameW first. These lexical
// keys cover ordinary slash/case/trailing-separator aliases, preserving roots.
inline std::wstring DirectoryKey(std::wstring path) {
  for (wchar_t &ch : path) ch = ch == L'/' ? L'\\' : static_cast<wchar_t>(towlower(ch));
  while (path.size() > 1 && path.back() == L'\\' &&
         !(path.size() == 3 && path[1] == L':')) path.pop_back();
  return path;
}
inline bool IsDefaultDirectory(const std::wstring &absolute, const std::wstring &localAppData) {
  const auto key = DirectoryKey(absolute), base = DirectoryKey(localAppData);
  return key == base+L"\\penicillin" || key == base+L"\\"+LegacyDirectory;
}
inline std::wstring ProfileSuffix(const std::wstring &absolute) {
  std::uint64_t hash = 14695981039346656037ull;
  for (wchar_t ch : absolute) { hash ^= static_cast<unsigned>(towlower(ch)); hash *= 1099511628211ull; }
  return L".profile."+std::to_wstring(hash);
}
inline std::vector<std::wstring> ExplicitLocks(const std::wstring &absolute) {
  const auto key = DirectoryKey(absolute);
  // Keep the old exact absolute-path hash as well as the common normalized
  // spellings. Older binaries did not trim trailing separators.
  return {std::wstring(DefaultMutex)+ProfileSuffix(key),
          std::wstring(LegacyMutex)+ProfileSuffix(absolute),
          std::wstring(LegacyMutex)+ProfileSuffix(key),
          std::wstring(LegacyMutex)+ProfileSuffix(!key.empty() && key.back()==L'\\'?key:key+L"\\")};
}
inline std::vector<std::wstring> DefaultLocks(const std::wstring &localAppData) {
  std::vector<std::wstring> names{DefaultMutex,LegacyMutex};
  const auto base=DirectoryKey(localAppData);
  for (const auto *folder : {L"Penicillin",LegacyDirectory}) {
    const auto path=base+L"\\"+folder;
    // Older binaries permit --profile to target their own default directory.
    // Cover its common spellings before reading the migration source.
    names.push_back(std::wstring(LegacyMutex)+ProfileSuffix(path));
    names.push_back(std::wstring(LegacyMutex)+ProfileSuffix(path+L"\\"));
  }
  return names;
}

enum class LockResult { Acquired, AlreadyRunning, Failed };
class InstanceLock {
public:
  ~InstanceLock() { close(); }
  InstanceLock() = default;
  InstanceLock(const InstanceLock&) = delete;
  InstanceLock& operator=(const InstanceLock&) = delete;

  LockResult acquire(const std::wstring &name, const std::wstring &legacy = L"") {
    return acquire(legacy.empty() ? std::vector<std::wstring>{name}
                                 : std::vector<std::wstring>{name,legacy});
  }
  LockResult acquire(const std::vector<std::wstring> &names) {
    close();
    std::vector<std::wstring> acquired;
    for (const auto &name : names) {
      if (std::find(acquired.begin(),acquired.end(),name) != acquired.end()) continue;
      HANDLE handle = nullptr;
      const auto result = one(name,handle);
      if (result != LockResult::Acquired) { close(); return result; }
      handles_.push_back(handle); acquired.push_back(name);
    }
    return LockResult::Acquired;
  }
  DWORD error() const { return error_; }

private:
  std::vector<HANDLE> handles_;
  DWORD error_ = ERROR_SUCCESS;
  LockResult one(const std::wstring &name, HANDLE &handle) {
    SetLastError(ERROR_SUCCESS);
    handle = CreateMutexW(nullptr, TRUE, name.c_str());
    error_ = GetLastError();
    if (!handle) return LockResult::Failed;
    if (error_ == ERROR_ALREADY_EXISTS) {
      CloseHandle(handle); handle = nullptr;
      return LockResult::AlreadyRunning;
    }
    return LockResult::Acquired;
  }
  void close() {
    for (HANDLE handle : handles_) { ReleaseMutex(handle); CloseHandle(handle); }
    handles_.clear();
  }
};

enum class State { Existing, Created, Migrated, Failed };
struct Result {
  State state = State::Failed;
  DWORD error = ERROR_SUCCESS;
  // Nonempty only when cleanup could not remove this attempt's staging folder.
  std::wstring leftover;
  explicit operator bool() const { return state != State::Failed; }
};
struct Operations {
  decltype(&CopyFileW) copyFile = CopyFileW;
  decltype(&MoveFileExW) publish = MoveFileExW;
};

namespace detail {
inline bool missing(DWORD error) {
  return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}
inline std::wstring join(const std::wstring &directory, const std::wstring &name) {
  return directory + L"\\" + name;
}

// Used exclusively on a unique staging directory created by this invocation.
// Reparse points are removed as entries, never traversed.
inline bool removeStage(const std::wstring &directory) {
  WIN32_FIND_DATAW entry{};
  HANDLE search = FindFirstFileW(join(directory, L"*").c_str(), &entry);
  bool ok = true;
  if (search != INVALID_HANDLE_VALUE) {
    do {
      if (wcscmp(entry.cFileName, L".") == 0 || wcscmp(entry.cFileName, L"..") == 0) continue;
      const auto path = join(directory, entry.cFileName);
      if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
          !(entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        if (!removeStage(path)) ok = false;
      } else {
        if (entry.dwFileAttributes & FILE_ATTRIBUTE_READONLY)
          SetFileAttributesW(path.c_str(), entry.dwFileAttributes & ~FILE_ATTRIBUTE_READONLY);
        const BOOL removed = (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                                 ? RemoveDirectoryW(path.c_str()) : DeleteFileW(path.c_str());
        if (!removed) ok = false;
      }
    } while (FindNextFileW(search, &entry));
    if (GetLastError() != ERROR_NO_MORE_FILES) ok = false;
    FindClose(search);
  } else if (GetLastError() != ERROR_FILE_NOT_FOUND) {
    ok = false;
  }
  return RemoveDirectoryW(directory.c_str()) && ok;
}

inline bool copyTree(const std::wstring &source, const std::wstring &destination,
                     const Operations &operations, DWORD &error, unsigned depth = 0) {
  if (depth > 64) { error = ERROR_DIRECTORY; return false; }
  WIN32_FIND_DATAW entry{};
  HANDLE search = FindFirstFileW(join(source, L"*").c_str(), &entry);
  if (search == INVALID_HANDLE_VALUE) {
    error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND;
  }
  bool ok = true;
  do {
    if (wcscmp(entry.cFileName, L".") == 0 || wcscmp(entry.cFileName, L"..") == 0) continue;
    if (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
      error = ERROR_NOT_SUPPORTED; ok = false; break;
    }
    const auto from = join(source, entry.cFileName), to = join(destination, entry.cFileName);
    if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      if (!CreateDirectoryW(to.c_str(), nullptr)) { error = GetLastError(); ok = false; break; }
      if (!copyTree(from, to, operations, error, depth+1)) { ok = false; break; }
    } else if (!operations.copyFile(from.c_str(), to.c_str(), TRUE)) {
      error = GetLastError(); ok = false; break;
    }
  } while (FindNextFileW(search, &entry));
  if (ok && GetLastError() != ERROR_NO_MORE_FILES) { error = GetLastError(); ok = false; }
  FindClose(search);
  return ok;
}
} // namespace detail

// The caller must hold the default and legacy instance locks for migration.
// Explicit profiles pass migrate=false and never inspect the legacy directory.
inline Result Prepare(const std::wstring &target, const std::wstring &legacy,
                      bool migrate, const Operations &operations = {}) {
  DWORD attributes = GetFileAttributesW(target.c_str());
  if (attributes != INVALID_FILE_ATTRIBUTES)
    return {(attributes & FILE_ATTRIBUTE_DIRECTORY) ? State::Existing : State::Failed,
            static_cast<DWORD>((attributes & FILE_ATTRIBUTE_DIRECTORY) ? ERROR_SUCCESS : ERROR_DIRECTORY), {}};
  DWORD error = GetLastError();
  if (!detail::missing(error)) return {State::Failed, error, {}};

  DWORD source = INVALID_FILE_ATTRIBUTES;
  if (migrate) {
    source = GetFileAttributesW(legacy.c_str());
    error = GetLastError();
    if (source == INVALID_FILE_ATTRIBUTES && !detail::missing(error))
      return {State::Failed, error, {}};
    if (source != INVALID_FILE_ATTRIBUTES &&
        (!(source & FILE_ATTRIBUTE_DIRECTORY) || (source & FILE_ATTRIBUTE_REPARSE_POINT)))
      return {State::Failed, ERROR_NOT_SUPPORTED, {}};
  }
  if (source == INVALID_FILE_ATTRIBUTES) {
    if (CreateDirectoryW(target.c_str(), nullptr)) return {State::Created, ERROR_SUCCESS, {}};
    error = GetLastError();
    // A concurrently created folder is usable, but never overwrite a file.
    attributes = GetFileAttributesW(target.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY))
      return {State::Existing, ERROR_SUCCESS, {}};
    return {State::Failed, error, {}};
  }

  std::wstring stage;
  for (unsigned attempt = 0; attempt < 100; ++attempt) {
    stage = target + L".migration-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
            std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(attempt);
    if (CreateDirectoryW(stage.c_str(), nullptr)) break;
    error = GetLastError();
    if (error != ERROR_ALREADY_EXISTS || attempt == 99) return {State::Failed, error, {}};
  }
  if (detail::copyTree(legacy, stage, operations, error)) {
    if (operations.publish(stage.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH))
      return {State::Migrated, ERROR_SUCCESS, {}};
    error = GetLastError();
  }
  // A failed final rename leaves target untouched (no REPLACE_EXISTING flag).
  const bool cleaned = detail::removeStage(stage);
  return {State::Failed, error, cleaned ? L"" : stage};
}

} // namespace penicillinProfile
