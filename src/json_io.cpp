#include "json_io.hpp"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTextStream>

AppConfig loadConfig(const QString& path) {
  AppConfig cfg;
  QFile f(path);
  if (!f.exists()) {
    // padrão
    cfg.groups = { MacroGroup{ .name = "Grupo 1" } };
    return cfg;
  }
  if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
    cfg.groups = { MacroGroup{ .name = "Grupo 1" } };
    return cfg;
  }
  QByteArray data = f.readAll();
  f.close();

  QJsonParseError err{};
  QJsonDocument doc = QJsonDocument::fromJson(data, &err);
  if (err.error != QJsonParseError::NoError || !doc.isObject()) {
    cfg.groups = { MacroGroup{ .name = "Grupo 1" } };
    return cfg;
  }
  QJsonObject root = doc.object();
  cfg.global_delay = root.value("global_delay").toDouble(1.0);
  cfg.multi_hotkey = root.value("multi_hotkey").toString("").trimmed();
  cfg.groups.clear();
  const auto groupsVal = root.value("groups");
  if (groupsVal.isArray()) {
    const auto arr = groupsVal.toArray();
    for (const auto& gval : arr) {
      if (!gval.isObject()) continue;
      cfg.groups.push_back(groupFromJson(gval.toObject()));
    }
  }
  if (cfg.groups.empty()) {
    cfg.groups = { MacroGroup{ .name = "Grupo 1" } };
  }
  return cfg;
}

bool saveConfig(const QString& path, const AppConfig& cfg) {
  QJsonObject root;
  root.insert("global_delay", cfg.global_delay);
  root.insert("multi_hotkey", cfg.multi_hotkey);
  QJsonArray arr;
  for (const auto& g : cfg.groups) {
    arr.append(groupToJson(g));
  }
  root.insert("groups", arr);
  QJsonDocument doc(root);

  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
    return false;
  }
  // UTF-8 com identação (QJsonDocument já fornece QByteArray em UTF-8)
  const QByteArray bytes = doc.toJson(QJsonDocument::Indented);
  f.write(bytes);
  f.close();
  return true;
}
