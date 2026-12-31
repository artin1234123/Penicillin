#ifndef PENICILLIN_SHORTCUTS_CORE_H
#define PENICILLIN_SHORTCUTS_CORE_H

#include <cstddef>
#include <locale>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace inkKeys {
// Values intentionally match Windows MOD_* without importing Windows headers.
constexpr unsigned modifierAlt = 1;
constexpr unsigned modifierControl = 2;
constexpr unsigned modifierShift = 4;
constexpr std::size_t maxSettingsBytes = 64 * 1024;

struct Binding {
  unsigned modifiers = 0;
  unsigned key = 0;
};
inline bool operator==(Binding a, Binding b) {
  return a.modifiers == b.modifiers && a.key == b.key;
}
inline bool operator!=(Binding a, Binding b) { return !(a == b); }
struct StoredBinding {
  int id = 0;
  Binding binding;
};

inline bool validBinding(Binding b) {
  if (b.key == 0)
    return b.modifiers == 0;
  if ((b.modifiers & ~(modifierAlt | modifierControl | modifierShift)) != 0)
    return false;
  const bool functionKey = b.key >= 0x70 && b.key <= 0x87;
  const bool ordinaryKey =
      b.key == 0x08 || b.key == 0x09 || b.key == 0x0D || b.key == 0x1B ||
      (b.key >= 0x20 && b.key <= 0x28) || b.key == 0x2D || b.key == 0x2E ||
      (b.key >= 0x30 && b.key <= 0x39) ||
      (b.key >= 0x41 && b.key <= 0x5A) ||
      (b.key >= 0x60 && b.key <= 0x6F) ||
      (b.key >= 0xBA && b.key <= 0xC0) ||
      (b.key >= 0xDB && b.key <= 0xDF) || b.key == 0xE2;
  return functionKey || ordinaryKey;
}

// Ordinary keys without Ctrl/Alt belong to the drawing surface, never to
// RegisterHotKey. Keep existing function-key registrations compatible.
inline bool localBinding(Binding b) {
  return b.key && validBinding(b) &&
         !(b.modifiers & (modifierControl | modifierAlt)) &&
         !(b.key >= 0x70 && b.key <= 0x87);
}
inline int localAction(const std::vector<StoredBinding> &items, Binding pressed) {
  if (!localBinding(pressed)) return -1;
  for (const auto &item : items)
    if (item.binding == pressed) return item.id;
  return -1;
}

inline bool validBindings(const std::vector<StoredBinding> &items) {
  if (items.size() > 256)
    return false;
  std::set<int> ids;
  std::set<std::pair<unsigned, unsigned>> chords;
  for (const auto &item : items) {
    if (item.id < 0 || item.id > 0xBFFF || !ids.insert(item.id).second ||
        !validBinding(item.binding))
      return false;
    if (item.binding.key &&
        !chords.insert({item.binding.modifiers, item.binding.key}).second)
      return false;
  }
  return true;
}

inline std::string serializeBindings(const std::vector<StoredBinding> &items) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << "BZKEYS 1\n";
  for (const auto &item : items)
    out << item.id << ' ' << item.binding.modifiers << ' ' << item.binding.key
        << '\n';
  return out.str();
}

// Invalid input never modifies the caller's current settings.
inline bool parseBindings(const std::string &text,
                          std::vector<StoredBinding> &result) {
  if (text.size() > maxSettingsBytes)
    return false;
  std::istringstream in(text);
  in.imbue(std::locale::classic());
  std::string magic;
  int version = 0;
  if (!(in >> magic >> version) || magic != "BZKEYS" || version != 1)
    return false;
  std::vector<StoredBinding> next;
  while (true) {
    in >> std::ws;
    if (in.eof())
      break;
    long long id = 0, modifiers = 0, key = 0;
    if (!(in >> id >> modifiers >> key) || id < 0 || id > 0xBFFF ||
        modifiers < 0 || modifiers > 7 || key < 0 || key > 255)
      return false;
    next.push_back({static_cast<int>(id),
                    {static_cast<unsigned>(modifiers),
                     static_cast<unsigned>(key)}});
    if (next.size() > 256)
      return false;
  }
  if (!validBindings(next))
    return false;
  result = std::move(next);
  return true;
}
} // namespace inkKeys
#endif
