#pragma once

/*
 Persistência de configuração em JSON (macro_config.json)
 - Caminho: arquivo no diretório de trabalho atual (como no Python).
 - Codificação: UTF-8.
 - Estrutura: igual ao script original.
*/

#include "macro_model.hpp"
#include <QString>
#include <vector>

struct AppConfig {
  double global_delay{1.0};
  QString multi_hotkey{""};
  std::vector<MacroGroup> groups{};
};

// Lê o arquivo de configuração. Em caso de erro, retorna config padrão.
AppConfig loadConfig(const QString& path);

// Salva a configuração. Retorna true se ok.
bool saveConfig(const QString& path, const AppConfig& cfg);
