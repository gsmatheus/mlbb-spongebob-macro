#pragma once

/*
 Hook global de mouse (Windows)
 - WH_MOUSE_LL para capturar botão direito (down) e emitir toggle.
 - Consulta do botão esquerdo é feita no executor (GetAsyncKeyState).
*/

#include <QObject>
#include <windows.h>

class MouseHook : public QObject {
  Q_OBJECT
public:
  explicit MouseHook(QObject* parent = nullptr);
  ~MouseHook();

  bool install();
  void uninstall();

signals:
  void rightButtonDown();

private:
  static LRESULT CALLBACK LowLevelMouseProc(int nCode, WPARAM wParam, LPARAM lParam);
  static MouseHook* instance_;
  HHOOK hook_{nullptr};
};
