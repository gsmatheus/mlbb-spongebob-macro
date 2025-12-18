#include "macro_model.hpp"
#include <QStringList>

static int toIntSafe(const QJsonValue& v, int def) {
  if (v.isDouble()) return static_cast<int>(v.toDouble(def));
  if (v.isString()) return v.toString().toInt();
  return def;
}

static double toDoubleSafe(const QJsonValue& v, double def) {
  if (v.isDouble()) return v.toDouble(def);
  if (v.isString()) return v.toString().toDouble();
  return def;
}

MacroGroup groupFromJson(const QJsonObject& obj) {
  MacroGroup g;
  g.name = obj.value("name").toString("Grupo");
  g.hotkey = obj.value("hotkey").toString("").trimmed();
  g.use_global_delay = obj.value("use_global_delay").toBool(true);
  g.delay = toDoubleSafe(obj.value("delay"), 1.0);
  g.selected = obj.value("selected").toBool(false);
  g.loop_enabled = obj.value("loop_enabled").toBool(false);
  g.loop_running = false;

  g.keys.clear();
  const auto keysVal = obj.value("keys");
  if (keysVal.isArray()) {
    const auto arr = keysVal.toArray();
    for (const auto& itemVal : arr) {
      if (!itemVal.isObject()) continue;
      const auto item = itemVal.toObject();
      KeyAction ka;
      ka.key = item.value("key").toString("").trimmed();
      ka.repeats = toIntSafe(item.value("repeats"), 1);
      if (!ka.key.isEmpty()) {
        g.keys.push_back(ka);
      }
    }
  }
  return g;
}

QJsonObject groupToJson(const MacroGroup& g) {
  QJsonObject obj;
  obj.insert("name", g.name);
  obj.insert("hotkey", g.hotkey);
  obj.insert("use_global_delay", g.use_global_delay);
  obj.insert("delay", g.delay);
  obj.insert("selected", g.selected);
  obj.insert("loop_enabled", g.loop_enabled);
  QJsonArray arr;
  for (const auto& ka : g.keys) {
    QJsonObject kobj;
    kobj.insert("key", ka.key);
    kobj.insert("repeats", ka.repeats);
    arr.append(kobj);
  }
  obj.insert("keys", arr);
  return obj;
}
