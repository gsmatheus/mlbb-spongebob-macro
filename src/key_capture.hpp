#pragma once

#include <QObject>
#include <QString>
#include <windows.h>

/*
 Captura global do próximo hotkey (uma combinação simultânea).
 WH_KEYBOARD_LL + agregação de modificadores e tecla principal.
 Emite a string estilo "ctrl+q".
*/
class KeyCapture : public QObject {
  Q_OBJECT
public:
  explicit KeyCapture(QObject* parent = nullptr);
  ~KeyCapture();

  bool startOnce();
  void cancel();

signals:
  void captured(const QString& combo);

private:
  static LRESULT CALLBACK LowLevelKeyboardProc(int code, WPARAM wParam, LPARAM lParam);
  static KeyCapture* instance_;
  HHOOK hook_{nullptr};
  bool finished_{false};
};
