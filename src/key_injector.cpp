#include "key_injector.hpp"
#include <QStringList>
#include <array>
#include <algorithm>
#include <QDebug>

static UINT vkFromString(const QString& s) {
  const QString t = s.trimmed().toLower();
  if (t.startsWith('f')) {
    bool ok = false;
    int n = t.mid(1).toInt(&ok);
    if (ok && n >= 1 && n <= 24) {
      return VK_F1 + (n - 1);
    }
  }
  if (t.size() == 1) {
    const QChar c = t[0];
    if (c.isDigit()) {
      return static_cast<UINT>(c.unicode()); // '0'..'9' -> 0x30..0x39
    }
    if (c.isLetter()) {
      // 'A'..'Z' -> 0x41..0x5A
      return static_cast<UINT>(c.toUpper().unicode());
    }
  }
  if (t == "enter") return VK_RETURN;
  if (t == "space") return VK_SPACE;
  if (t == "tab") return VK_TAB;
  if (t == "esc" || t == "escape") return VK_ESCAPE;
  // add more mappings if needed
  return 0;
}

std::optional<HotkeyCombo> parseHotkey(const QString& str) {
  if (str.trimmed().isEmpty()) return std::nullopt;
  QStringList parts = str.toLower().split('+', Qt::SkipEmptyParts);
  UINT mods = 0;
  UINT vk = 0;
  for (const auto& p : parts) {
    const QString t = p.trimmed();
    if (t == "ctrl" || t == "control") mods |= MOD_CONTROL;
    else if (t == "shift") mods |= MOD_SHIFT;
    else if (t == "alt") mods |= MOD_ALT;
    else {
      vk = vkFromString(t);
    }
  }
  if (vk == 0) return std::nullopt;
  return HotkeyCombo{mods, vk};
}

static void sendKeyDown(UINT vk) {
  INPUT input{};
  input.type = INPUT_KEYBOARD;
  input.ki.wVk = vk;
  input.ki.dwFlags = 0;
  SendInput(1, &input, sizeof(INPUT));
}

static void sendKeyUp(UINT vk) {
  INPUT input{};
  input.type = INPUT_KEYBOARD;
  input.ki.wVk = vk;
  input.ki.dwFlags = KEYEVENTF_KEYUP;
  SendInput(1, &input, sizeof(INPUT));
}

void pressAndRelease(const QString& str) {
  auto combo = parseHotkey(str);
  if (!combo.has_value()) return;
  const UINT mods = combo->mods;
  const UINT vk = combo->vk;
  qDebug() << "[Injector] pressAndRelease" << str << "mods" << mods << "vk" << vk;
  std::array<UINT,3> modOrderDown{};
  size_t mcount = 0;
  if (mods & MOD_CONTROL) modOrderDown[mcount++] = VK_CONTROL;
  if (mods & MOD_SHIFT)   modOrderDown[mcount++] = VK_SHIFT;
  if (mods & MOD_ALT)     modOrderDown[mcount++] = VK_MENU;
  for (size_t i=0;i<mcount;i++) sendKeyDown(modOrderDown[i]);
  sendKeyDown(vk);
  sendKeyUp(vk);
  for (size_t i=0;i<mcount;i++) sendKeyUp(modOrderDown[mcount-1-i]);
}
