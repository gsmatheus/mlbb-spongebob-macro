#include "keyboard_hook.hpp"
#include <QDebug>

KeyboardHook* KeyboardHook::instance_ = nullptr;

KeyboardHook::KeyboardHook(QObject* parent) : QObject(parent) {}
KeyboardHook::~KeyboardHook() { uninstall(); }

bool KeyboardHook::install() {
  if (hook_) return true;
  instance_ = this;
  hook_ = SetWindowsHookEx(WH_KEYBOARD_LL, LowLevelKeyboardProc, GetModuleHandle(nullptr), 0);
  qDebug() << "[KeyboardHook] install:" << (hook_ != nullptr);
  return hook_ != nullptr;
}

void KeyboardHook::uninstall() {
  if (hook_) {
    UnhookWindowsHookEx(hook_);
    hook_ = nullptr;
    qDebug() << "[KeyboardHook] uninstall";
  }
  instance_ = nullptr;
}

static QString vkToName(UINT vk) {
  if (vk >= 'A' && vk <= 'Z') return QString(QChar::fromLatin1((char)vk)).toLower();
  if (vk >= '0' && vk <= '9') return QString(QChar::fromLatin1((char)vk));
  if (vk >= VK_F1 && vk <= VK_F24) return QString("f%1").arg(vk - VK_F1 + 1);
  if (vk == VK_RETURN) return "enter";
  if (vk == VK_SPACE) return "space";
  if (vk == VK_TAB) return "tab";
  if (vk == VK_ESCAPE) return "esc";
  if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) return "alt";
  if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) return "ctrl";
  if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) return "shift";
  return QString("vk_%1").arg(vk);
}

LRESULT CALLBACK KeyboardHook::LowLevelKeyboardProc(int code, WPARAM wParam, LPARAM lParam) {
  if (code == HC_ACTION && instance_) {
    if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
      auto* kb = reinterpret_cast<KBDLLHOOKSTRUCT*>(lParam);
      const UINT vk = kb->vkCode;
      if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) {
        if (!instance_->alt_down_) {
          instance_->alt_down_ = true;
          qDebug() << "[KeyboardHook] combo:" << "alt";
          emit instance_->comboPressed(QString("alt"));
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
      }
      if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) {
        if (!instance_->ctrl_down_) {
          instance_->ctrl_down_ = true;
          qDebug() << "[KeyboardHook] combo:" << "ctrl";
          emit instance_->comboPressed(QString("ctrl"));
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
      }
      if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) {
        if (!instance_->shift_down_) {
          instance_->shift_down_ = true;
          qDebug() << "[KeyboardHook] combo:" << "shift";
          emit instance_->comboPressed(QString("shift"));
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
      }
      const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
      const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
      const bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
      QString combo;
      if (ctrl) combo += "ctrl+";
      if (shift) combo += "shift+";
      if (alt) combo += "alt+";
      QString keyName = vkToName(vk);
      // Se for apenas modificador, preferir nome simples sem '+'
      if ((vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) && combo == "alt+") {
        combo = "alt";
      } else if ((vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) && combo == "ctrl+") {
        combo = "ctrl";
      } else if ((vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) && combo == "shift+") {
        combo = "shift";
      } else {
        combo += keyName;
      }
      qDebug() << "[KeyboardHook] combo:" << combo;
      emit instance_->comboPressed(combo);
    } else if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP) {
      auto* kb = reinterpret_cast<KBDLLHOOKSTRUCT*>(lParam);
      const UINT vk = kb->vkCode;
      if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) instance_->alt_down_ = false;
      if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) instance_->ctrl_down_ = false;
      if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) instance_->shift_down_ = false;
    }
  }
  return CallNextHookEx(nullptr, code, wParam, lParam);
}
