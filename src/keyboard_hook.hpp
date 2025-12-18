#pragma once

#include <QObject>
#include <QString>
#include <windows.h>

/*
 Hook global de teclado (contínuo)
 - Emite combos estilo "ctrl+q", "alt", etc. em WM_KEYDOWN/WM_SYSKEYDOWN.
 - Útil para hotkeys somente modificador (ex.: "alt") que RegisterHotKey não cobre bem.
*/
class KeyboardHook : public QObject {
  Q_OBJECT
public:
  explicit KeyboardHook(QObject* parent = nullptr);
  ~KeyboardHook();

  bool install();
  void uninstall();

signals:
  void comboPressed(const QString& combo);

private:
  static LRESULT CALLBACK LowLevelKeyboardProc(int code, WPARAM wParam, LPARAM lParam);
  static KeyboardHook* instance_;
  HHOOK hook_{nullptr};
  bool alt_down_{false};
  bool ctrl_down_{false};
  bool shift_down_{false};
};
