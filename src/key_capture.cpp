#include "key_capture.hpp"
#include <set>

KeyCapture* KeyCapture::instance_ = nullptr;

KeyCapture::KeyCapture(QObject* parent) : QObject(parent) {}
KeyCapture::~KeyCapture() { cancel(); }

bool KeyCapture::startOnce() {
  if (hook_) return true;
  finished_ = false;
  instance_ = this;
  hook_ = SetWindowsHookEx(WH_KEYBOARD_LL, LowLevelKeyboardProc, GetModuleHandle(nullptr), 0);
  return hook_ != nullptr;
}

void KeyCapture::cancel() {
  if (hook_) {
    UnhookWindowsHookEx(hook_);
    hook_ = nullptr;
  }
  instance_ = nullptr;
}

LRESULT CALLBACK KeyCapture::LowLevelKeyboardProc(int code, WPARAM wParam, LPARAM lParam) {
  if (code == HC_ACTION && instance_) {
    KBDLLHOOKSTRUCT* kb = reinterpret_cast<KBDLLHOOKSTRUCT*>(lParam);
    if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
      const UINT vk = kb->vkCode;
      bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
      bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
      bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
      QString combo;
      if (ctrl) combo += "ctrl+";
      if (shift) combo += "shift+";
      if (alt) combo += "alt+";
      // map vk to character
      if (vk >= 'A' && vk <= 'Z') {
        combo += QChar::fromLatin1(static_cast<char>(vk)).toLower();
      } else if (vk >= '0' && vk <= '9') {
        combo += QChar::fromLatin1(static_cast<char>(vk));
      } else if (vk == VK_RETURN) combo += "enter";
      else if (vk == VK_SPACE) combo += "space";
      else if (vk == VK_TAB) combo += "tab";
      else if (vk == VK_ESCAPE) combo += "esc";
      else {
        // default: hex vk
        combo += QString("vk_%1").arg(vk);
      }
      instance_->finished_ = true;
      instance_->cancel();
      emit instance_->captured(combo);
      return 1;
    }
  }
  return CallNextHookEx(nullptr, code, wParam, lParam);
}
