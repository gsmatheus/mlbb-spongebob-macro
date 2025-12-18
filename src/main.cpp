#include "macro_app.hpp"
#include <QApplication>
#include <QPalette>
#include <QColor>

static void applyLightPalette(QApplication& app) {
  app.setStyle("Fusion");
  QPalette pal;
  pal.setColor(QPalette::Window, QColor(245,245,245));
  pal.setColor(QPalette::WindowText, QColor(0,0,0));
  pal.setColor(QPalette::Base, QColor(255,255,255));
  pal.setColor(QPalette::AlternateBase, QColor(240,240,240));
  pal.setColor(QPalette::Text, QColor(0,0,0));
  pal.setColor(QPalette::Button, QColor(245,245,245));
  pal.setColor(QPalette::ButtonText, QColor(0,0,0));
  pal.setColor(QPalette::ToolTipBase, QColor(255,255,255));
  pal.setColor(QPalette::ToolTipText, QColor(0,0,0));
  pal.setColor(QPalette::Highlight, QColor(0,120,215));
  pal.setColor(QPalette::HighlightedText, QColor(255,255,255));
  pal.setColor(QPalette::Disabled, QPalette::Text, QColor(120,120,120));
  pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(120,120,120));
  app.setPalette(pal);
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  applyLightPalette(app);
  MacroApp window;
  window.show();
  return app.exec();
}
