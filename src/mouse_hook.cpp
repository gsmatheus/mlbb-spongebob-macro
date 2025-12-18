#include "mouse_hook.hpp"
#include <QDebug>

MouseHook* MouseHook::instance_ = nullptr;

MouseHook::MouseHook(QObject* parent) : QObject(parent) {}
MouseHook::~MouseHook() { uninstall(); }

bool MouseHook::install() {
  if (hook_) return true;
  instance_ = this;
  hook_ = SetWindowsHookEx(WH_MOUSE_LL, LowLevelMouseProc, GetModuleHandle(nullptr), 0);
  return hook_ != nullptr;
}

void MouseHook::uninstall() {
  if (hook_) {
    UnhookWindowsHookEx(hook_);
    hook_ = nullptr;
  }
  instance_ = nullptr;
}

LRESULT CALLBACK MouseHook::LowLevelMouseProc(int nCode, WPARAM wParam, LPARAM lParam) {
  if (nCode == HC_ACTION && instance_) {
    if (wParam == WM_RBUTTONDOWN) {
      qDebug() << "[MouseHook] right button down (toggle)";
      emit instance_->rightButtonDown();
    }
  }
  return CallNextHookEx(nullptr, nCode, wParam, lParam);
}
