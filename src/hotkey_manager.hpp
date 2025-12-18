#pragma once

/*
 Registro de hotkeys globais (WinAPI RegisterHotKey)
 - Mapeia string para MOD_* + VK_* (usa parseHotkey).
 - Emite sinais Qt quando hotkeys são acionadas.
*/

#include <QObject>
#include <QString>
#include <vector>
#include <windows.h>

class HotkeyManager : public QObject {
  Q_OBJECT
public:
  explicit HotkeyManager(QObject* parent = nullptr);
  ~HotkeyManager();

  // Registra várias hotkeys e uma hotkey global.
  // Retorna IDs internos para futura remoção.
  std::vector<int> registerGroupHotkeys(const std::vector<QString>& hotkeys);
  int registerGlobalHotkey(const QString& hotkey);
  void unregisterAll();

signals:
  void groupHotkeyTriggered(int index);
  void globalHotkeyTriggered();

private:
  struct Entry { int id; int index; };
  std::vector<Entry> entries_;
  int global_id_{-1};
  HWND hidden_hwnd_{nullptr};

  void ensureHiddenWindow();
  void destroyHiddenWindow();
};
