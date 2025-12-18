#include "hotkey_manager.hpp"
#include "key_injector.hpp"
#include <unordered_map>
#include <QDebug>

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  if (msg == WM_HOTKEY) {
    // store in window user data: pointer to HotkeyManager
    auto* mgr = reinterpret_cast<HotkeyManager*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    if (!mgr) return DefWindowProc(hwnd, msg, wParam, lParam);
    const int id = static_cast<int>(wParam);
    // ids: group entries use 1000+index, global uses 50000
    if (id == 50000) {
      emit mgr->globalHotkeyTriggered();
    } else if (id >= 1000 && id < 20000) {
      const int index = id - 1000;
      emit mgr->groupHotkeyTriggered(index);
    }
    return 0;
  }
  return DefWindowProc(hwnd, msg, wParam, lParam);
}

HotkeyManager::HotkeyManager(QObject* parent) : QObject(parent) {}
HotkeyManager::~HotkeyManager() { unregisterAll(); destroyHiddenWindow(); }

void HotkeyManager::ensureHiddenWindow() {
  if (hidden_hwnd_) return;
  WNDCLASS wc{};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = GetModuleHandle(nullptr);
  wc.lpszClassName = L"BangHiddenHotkeyWindow";
  RegisterClass(&wc);
  hidden_hwnd_ = CreateWindowEx(0, wc.lpszClassName, L"", 0, 0,0,0,0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
  SetWindowLongPtr(hidden_hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
}

void HotkeyManager::destroyHiddenWindow() {
  if (hidden_hwnd_) {
    DestroyWindow(hidden_hwnd_);
    hidden_hwnd_ = nullptr;
  }
}

std::vector<int> HotkeyManager::registerGroupHotkeys(const std::vector<QString>& hotkeys) {
  ensureHiddenWindow();
  unregisterAll();
  std::vector<int> ids;
  for (int i=0;i<(int)hotkeys.size();++i) {
    const auto combo = parseHotkey(hotkeys[i]);
    if (!combo.has_value()) {
      qDebug() << "[HotkeyManager] parse failed for group index" << i << "hotkey" << hotkeys[i];
      continue;
    }
    const int id = 1000 + i;
    if (RegisterHotKey(hidden_hwnd_, id, combo->mods, combo->vk)) {
      entries_.push_back({id, i});
      ids.push_back(id);
      qDebug() << "[HotkeyManager] registered group hotkey id" << id << "index" << i << "mods" << combo->mods << "vk" << combo->vk;
    }
    else {
      qDebug() << "[HotkeyManager] RegisterHotKey failed for index" << i << "mods" << combo->mods << "vk" << combo->vk << "err" << GetLastError();
    }
  }
  return ids;
}

int HotkeyManager::registerGlobalHotkey(const QString& hotkey) {
  ensureHiddenWindow();
  const auto combo = parseHotkey(hotkey);
  if (!combo.has_value()) return -1;
  const int id = 50000;
  if (RegisterHotKey(hidden_hwnd_, id, combo->mods, combo->vk)) {
    global_id_ = id;
    qDebug() << "[HotkeyManager] registered global hotkey id" << id << "mods" << combo->mods << "vk" << combo->vk;
    return id;
  }
  qDebug() << "[HotkeyManager] RegisterHotKey failed for global mods" << combo->mods << "vk" << combo->vk << "err" << GetLastError();
  return -1;
}

void HotkeyManager::unregisterAll() {
  if (!hidden_hwnd_) return;
  for (const auto& e : entries_) {
    UnregisterHotKey(hidden_hwnd_, e.id);
  }
  entries_.clear();
  if (global_id_ != -1) {
    UnregisterHotKey(hidden_hwnd_, global_id_);
    global_id_ = -1;
  }
  qDebug() << "[HotkeyManager] unregisterAll";
}
