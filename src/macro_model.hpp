#pragma once

/*
 Macro por Grupos (Bluestacks-friendly)
 
 Principais melhorias vs. versão Python:
 - Thread-safety via sinais/slots Qt e estados explícitos.
 - Backpressure em fila limitada para evitar travamentos por excesso.
 - Estrutura clara e separação de responsabilidades (Clean Code).
 
 Este módulo espelha os dataclasses Python:
 - KeyAction
 - MacroGroup
 e helpers de conversão para JSON.
*/

#include <QString>
#include <QJsonObject>
#include <QJsonArray>
#include <vector>

struct KeyAction {
  QString key;
  int repeats{1};
};

struct MacroGroup {
  QString name{"Grupo"};
  QString hotkey{""};
  bool use_global_delay{true};
  double delay{1.0};
  std::vector<KeyAction> keys{};
  bool selected{false};
  bool loop_enabled{false};

  // estado interno (não serializa)
  bool loop_running{false};
};

// Converte QJsonObject -> MacroGroup (equivalente a group_from_dict)
MacroGroup groupFromJson(const QJsonObject& obj);

// Converte MacroGroup -> QJsonObject (equivalente a group_to_dict)
QJsonObject groupToJson(const MacroGroup& g);
