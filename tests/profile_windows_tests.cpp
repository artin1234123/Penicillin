#include "../profile_win.h"
#include <cstdlib>
#include <iostream>
#include <vector>

#define CHECK(x) do { if (!(x)) { \
  std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; std::exit(1); \
} } while (false)
namespace profile = penicillinProfile;

static std::wstring join(const std::wstring &directory, const std::wstring &name) {
  return directory+L"\\"+name;
}
static bool absent(const std::wstring &path) {
  return GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES &&
         profile::detail::missing(GetLastError());
}
static void createDirectory(const std::wstring &path) {
  CHECK(CreateDirectoryW(path.c_str(), nullptr));
}
static void write(const std::wstring &path, const std::string &bytes) {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(file != INVALID_HANDLE_VALUE);
  DWORD count = 0;
  CHECK(WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr));
  CHECK(count == bytes.size() && FlushFileBuffers(file));
  CHECK(CloseHandle(file));
}
static std::string read(const std::wstring &path) {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(file != INVALID_HANDLE_VALUE);
  LARGE_INTEGER length{};
  CHECK(GetFileSizeEx(file, &length) && length.QuadPart >= 0 && length.QuadPart < 100000);
  std::string bytes(static_cast<std::size_t>(length.QuadPart), '\0');
  DWORD count = 0;
  CHECK(ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr));
  CHECK(count == bytes.size());
  CHECK(CloseHandle(file));
  return bytes;
}

class IsolatedRoot {
public:
  std::wstring path;
  IsolatedRoot() {
    wchar_t temp[32768]{};
    const auto length = GetTempPathW(32768, temp);
    CHECK(length && length < 32768);
    path = std::wstring(temp)+L"Penicillin-migration-test-"+
           std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    // CREATE_NEW-directory semantics ensure cleanup owns this whole tree.
    createDirectory(path);
  }
  ~IsolatedRoot() { CHECK(profile::detail::removeStage(path)); }
};

static const std::vector<std::pair<std::wstring, std::string>> fixtureFiles = {
  {L"settings.txt", "4 4294927973\nsettings bytes\n"},
  {L"tools-v15.txt", "BZTOOLS 2\ntool preferences\n"},
  {L"tools-v14.txt", "BZTOOLS 1\nlegacy preferences\n"},
  {L"shortcuts.txt", "custom shortcuts\r\n"},
  {L"recovery.bzink", "BZINK 4\n0\n"},
  {L"recovery-unreadable-123.bzink", "unreadable original recovery\n"},
  {L"library\\\u0634\u06a9\u0644.bzlib", "BZLIB 1\nsaved shape\n"},
  {L"library\\nested\\binary.bin", std::string("\0\1\xFE\xFF", 4)}
};
static std::wstring legacyFixture(const std::wstring &parent) {
  const auto legacy = join(parent, L"legacy");
  createDirectory(legacy);
  createDirectory(join(legacy, L"library"));
  createDirectory(join(legacy, L"library\\nested"));
  createDirectory(join(legacy, L"empty-folder"));
  for (const auto &entry : fixtureFiles) write(join(legacy, entry.first), entry.second);
  CHECK(SetFileAttributesW(join(legacy, L"tools-v14.txt").c_str(), FILE_ATTRIBUTE_READONLY));
  return legacy;
}
static void unchangedFixture(const std::wstring &directory) {
  for (const auto &entry : fixtureFiles) CHECK(read(join(directory, entry.first)) == entry.second);
  CHECK(GetFileAttributesW(join(directory, L"tools-v14.txt").c_str()) & FILE_ATTRIBUTE_READONLY);
  CHECK(GetFileAttributesW(join(directory, L"empty-folder").c_str()) & FILE_ATTRIBUTE_DIRECTORY);
}
static void noStagingFolders(const std::wstring &target) {
  WIN32_FIND_DATAW entry{};
  HANDLE found = FindFirstFileW((target+L".migration-*").c_str(), &entry);
  if (found != INVALID_HANDLE_VALUE) FindClose(found);
  CHECK(found == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
}

static void successfulMigrationAndExistingProfile(const std::wstring &root) {
  const auto parent=join(root,L"success"); createDirectory(parent);
  const auto legacy=legacyFixture(parent), target=join(parent,L"Penicillin");
  const auto result=profile::Prepare(target,legacy,true);
  CHECK(result && result.state == profile::State::Migrated && result.leftover.empty());
  unchangedFixture(legacy); unchangedFixture(target); noStagingFolders(target);
  write(join(target,L"new-only.txt"),"keep this user data");
  CHECK(DeleteFileW(join(target,L"settings.txt").c_str()));
  write(join(target,L"settings.txt"),"new Penicillin settings");
  const auto again=profile::Prepare(target,legacy,true);
  CHECK(again && again.state == profile::State::Existing);
  CHECK(read(join(target,L"settings.txt")) == "new Penicillin settings");
  CHECK(read(join(target,L"new-only.txt")) == "keep this user data");
  unchangedFixture(legacy);
}

static int copyCalls=0;
static std::wstring observingTarget;
static BOOL WINAPI failSecondCopy(LPCWSTR from,LPCWSTR to,BOOL exclusive) {
  CHECK(absent(observingTarget)); // A partly copied profile must not be published.
  if (++copyCalls == 2) { SetLastError(ERROR_DISK_FULL); return FALSE; }
  return CopyFileW(from,to,exclusive);
}
static BOOL WINAPI failPublish(LPCWSTR,LPCWSTR,DWORD) {
  SetLastError(ERROR_ACCESS_DENIED); return FALSE;
}
static BOOL WINAPI racePublish(LPCWSTR source,LPCWSTR target,DWORD flags) {
  CHECK((flags & MOVEFILE_REPLACE_EXISTING) == 0);
  createDirectory(target);
  write(join(target,L"concurrent-data.txt"),"must not overwrite or merge");
  return MoveFileExW(source,target,flags);
}
static void failureAndRetry(const std::wstring &root) {
  const auto parent=join(root,L"failure"); createDirectory(parent);
  const auto legacy=legacyFixture(parent), target=join(parent,L"Penicillin");
  copyCalls=0; observingTarget=target;
  profile::Operations operations; operations.copyFile=failSecondCopy;
  auto result=profile::Prepare(target,legacy,true,operations);
  CHECK(!result && result.error == ERROR_DISK_FULL && result.leftover.empty() && copyCalls == 2);
  CHECK(absent(target)); unchangedFixture(legacy); noStagingFolders(target);
  operations.copyFile=CopyFileW; operations.publish=failPublish;
  result=profile::Prepare(target,legacy,true,operations);
  CHECK(!result && result.error == ERROR_ACCESS_DENIED && result.leftover.empty());
  CHECK(absent(target)); unchangedFixture(legacy); noStagingFolders(target);

  HANDLE locked=CreateFileW(join(legacy,L"settings.txt").c_str(),GENERIC_READ,0,nullptr,
                             OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  CHECK(locked != INVALID_HANDLE_VALUE);
  result=profile::Prepare(target,legacy,true);
  CHECK(!result && result.error == ERROR_SHARING_VIOLATION && absent(target));
  CHECK(CloseHandle(locked)); unchangedFixture(legacy); noStagingFolders(target);

  // A terminated earlier run's private staging directory is never mistaken
  // for a successfully migrated profile, reused, or deleted by a later run.
  const auto abandoned=target+L".migration-interrupted";
  createDirectory(abandoned); write(join(abandoned,L"settings.txt"),"partial copy");
  result=profile::Prepare(target,legacy,true);
  CHECK(result && result.state == profile::State::Migrated);
  unchangedFixture(target); unchangedFixture(legacy);
  CHECK(read(join(abandoned,L"settings.txt")) == "partial copy");
}
static void raceAndExplicitProfiles(const std::wstring &root) {
  const auto parent=join(root,L"race"); createDirectory(parent);
  const auto legacy=legacyFixture(parent), target=join(parent,L"Penicillin");
  profile::Operations operations; operations.publish=racePublish;
  const auto result=profile::Prepare(target,legacy,true,operations);
  CHECK(!result && result.leftover.empty());
  CHECK(read(join(target,L"concurrent-data.txt")) == "must not overwrite or merge");
  CHECK(absent(join(target,L"settings.txt"))); unchangedFixture(legacy); noStagingFolders(target);
  CHECK(profile::Prepare(target,legacy,true).state == profile::State::Existing);

  const auto explicitPath=join(parent,L"custom");
  CHECK(profile::Prepare(explicitPath,legacy,false).state == profile::State::Created);
  CHECK(absent(join(explicitPath,L"settings.txt")));
  CHECK(profile::Prepare(explicitPath,L"invalid legacy path",false).state == profile::State::Existing);
  const auto missingSource=join(parent,L"missing"), fresh=join(parent,L"fresh");
  CHECK(profile::Prepare(fresh,missingSource,true).state == profile::State::Created);
  const auto fileTarget=join(parent,L"file-target"); write(fileTarget,"keep file");
  CHECK(!profile::Prepare(fileTarget,legacy,true));
  CHECK(read(fileTarget) == "keep file");
}

static void compatibleInstanceLocks() {
  // Unique test mutexes only: never acquire a real application instance name.
  const std::wstring base=L"Local\\Penicillin-lock-test-"+
    std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
  const auto current=base+L"-new", legacy=base+L"-legacy";
  {
    profile::InstanceLock oldApp,newApp,probe;
    CHECK(oldApp.acquire(legacy) == profile::LockResult::Acquired);
    CHECK(newApp.acquire(current,legacy) == profile::LockResult::AlreadyRunning);
    // Failed acquisition released its first lock.
    CHECK(probe.acquire(current) == profile::LockResult::Acquired);
  }
  {
    profile::InstanceLock newApp,oldApp,secondNew,distinctProfile;
    CHECK(newApp.acquire(current,legacy) == profile::LockResult::Acquired);
    CHECK(oldApp.acquire(legacy) == profile::LockResult::AlreadyRunning);
    CHECK(secondNew.acquire(current,legacy) == profile::LockResult::AlreadyRunning);
    CHECK(distinctProfile.acquire(current+L".profile.123",legacy+L".profile.123") ==
          profile::LockResult::Acquired);
    profile::InstanceLock oldSameProfile;
    CHECK(oldSameProfile.acquire(legacy+L".profile.123") == profile::LockResult::AlreadyRunning);
  }
  profile::InstanceLock restarted;
  CHECK(restarted.acquire(current,legacy) == profile::LockResult::Acquired);
}

static void normalizedProfileIdentity(const std::wstring &root) {
  const auto base=join(root,L"Example Local AppData");
  CHECK(profile::IsDefaultDirectory(join(base,L"Penicillin"),base));
  CHECK(profile::IsDefaultDirectory(join(base,L"PENICILLIN\\"),base));
  CHECK(profile::IsDefaultDirectory(join(base,L"bzinibzbzini\\\\"),base));
  std::wstring slashPath=join(base,L"Penicillin\\");
  std::replace(slashPath.begin(),slashPath.end(),L'\\',L'/');
  CHECK(profile::IsDefaultDirectory(slashPath,base));
  CHECK(!profile::IsDefaultDirectory(join(base,L"Penicillin-custom"),base));
  CHECK(!profile::IsDefaultDirectory(join(base,L"Penicillin\\child"),base));
  CHECK(profile::DirectoryKey(L"C:\\") == L"c:\\");
  CHECK(profile::DirectoryKey(L"C:/") == L"c:\\");
  CHECK(profile::DirectoryKey(L"C:\\example\\test\\\\") == L"c:\\example\\test");
  const auto plain=join(root,L"custom"), trailing=plain+L"\\";
  const auto first=profile::ExplicitLocks(plain), second=profile::ExplicitLocks(trailing);
  CHECK(first.front() == second.front());
  CHECK(std::find(second.begin(),second.end(),std::wstring(profile::LegacyMutex)+
                  profile::ProfileSuffix(trailing)) != second.end());

  // Remap every production name into an isolated namespace before testing
  // collisions. These tests never acquire the user's real application mutexes.
  const auto prefix=L"Local\\Penicillin-alias-test-"+std::to_wstring(GetCurrentProcessId())+
                    L"-"+std::to_wstring(GetTickCount64());
  auto remap=[&](std::vector<std::wstring> names) {
    for (auto &name : names) name=prefix+profile::ProfileSuffix(name);
    return names;
  };
  {
    profile::InstanceLock plainApp,trailingApp;
    CHECK(plainApp.acquire(remap(first)) == profile::LockResult::Acquired);
    CHECK(trailingApp.acquire(remap(second)) == profile::LockResult::AlreadyRunning);
  }
  const auto defaults=remap(profile::DefaultLocks(base));
  for (const auto *folder : {L"Penicillin",profile::LegacyDirectory}) {
    for (const auto *suffix : {L"",L"\\"}) {
      const auto oldName=std::wstring(profile::LegacyMutex)+
                         profile::ProfileSuffix(join(base,folder)+suffix);
      const auto oldNames=remap({oldName});
      {
        profile::InstanceLock oldApp,newApp;
        CHECK(oldApp.acquire(oldNames) == profile::LockResult::Acquired);
        CHECK(newApp.acquire(defaults) == profile::LockResult::AlreadyRunning);
      }
      {
        profile::InstanceLock newApp,oldApp;
        CHECK(newApp.acquire(defaults) == profile::LockResult::Acquired);
        CHECK(oldApp.acquire(oldNames) == profile::LockResult::AlreadyRunning);
      }
    }
  }
}

int main() {
  IsolatedRoot root;
  successfulMigrationAndExistingProfile(root.path);
  failureAndRetry(root.path);
  raceAndExplicitProfiles(root.path);
  compatibleInstanceLocks();
  normalizedProfileIdentity(root.path);
  std::cout << "Profile migration and compatibility lock tests passed\n";
}
