#pragma once
#include "debugsession.h"

namespace Bennu {
// Imported memory images are comparison data only. The interpreter never
// receives executable code or memory from a file.
struct Replay {
  using State = QMap<QString, QString>;
  QString program;
  QList<QJsonObject> events;
  static bool delta(QString kind) {
    return kind == "change" || kind == "edit" || kind == "restore";
  }
  static QString key(int id, QString name) {
    return id ? "#" + QString::number(id) + " " + name : name;
  }
  static bool validPoints(const QString &rules) {
    if (rules.isEmpty())
      return true;
    static const QRegularExpression rule(
        "\\A[0-9]{1,10}:(?:global|local|public|private):[\\p{L}0-9_.\\[\\]]{1,"
        "511}\\z");
    auto entries = rules.split(';');
    if (entries.size() > 32 || rules.toUtf8().size() >= 24576)
      return false;
    for (const auto &item : entries)
      if (!rule.match(item).hasMatch())
        return false;
    return true;
  }
  static bool validBundle(const QJsonValue &value) {
    if (value.isUndefined())
      return true;
    if (!value.isString())
      return false;
    auto text = value.toString();
    if (text.size() > 16 * 1024 * 1024 || text.size() % 4)
      return false;
    auto bytes = text.toLatin1();
    return QByteArray::fromBase64(bytes).toBase64() == bytes;
  }
  static bool validReadings(QString data) {
    static const QRegularExpression digits("\\A[0-9a-f]*\\z");
    return data.size() <= 32768 * 16 && data.size() % 16 == 0 &&
           digits.match(data).hasMatch();
  }
  bool load(const QByteArray &bytes) {
    if (bytes.size() > 32 * 1024 * 1024)
      return false;
    auto obj = QJsonDocument::fromJson(bytes).object();
    auto array = obj.value("events").toArray();
    const int version = obj.value("version").toInt();
    if (obj.value("format") != "fpg-editor.bennugd.debug" ||
        (version != 1 && version != 2) || !obj.value("program").isString() ||
        array.isEmpty() || array.size() > DebugSession::capacity)
      return false;
    QList<QJsonObject> incoming;
    qint64 previous = 0, time = 0;
    for (const auto &item : std::as_const(array))
      incoming.append(item.toObject());
    int deltas = 0;
    qsizetype expanded = 0;
    for (qsizetype i = 0; i < incoming.size(); ++i) {
      const auto &e = incoming.at(i);
      auto seq = e.value("seq").toInteger(-1);
      auto ms = e.value("ms").toInteger(-1);
      auto kind = e.value("kind").toString();
      if (seq < 1 || seq > INT_MAX || (previous && seq != previous + 1) ||
          ms < time || kind.isEmpty() || kind.size() > 48)
        return false;
      if (delta(kind) &&
          (!e.value("variable").isString() || !e.value("before").isString() ||
           !e.value("after").isString() || e.value("ownerPid").toInt(-1) < 0))
        return false;
      if (e.contains("vm")) {
        auto vm = e["vm"].toObject();
        if (vm.contains("baseSeq")) {
          if (version != 2 || ++deltas > 64)
            return false;
          vm = DebugDelta::at(incoming, i);
          expanded += DebugDelta::size(vm);
          if (expanded > 23 * 1024 * 1024 * DebugDelta::groupSize)
            return false;
        }
        if ((vm.contains("points") &&
             (!vm["points"].isString() ||
              !validPoints(vm["points"].toString()))) ||
            !vm["readings"].isString() || !vm["clock"].isString() ||
            vm["clock"].toString().size() > 19 ||
            !validBundle(vm.value("bundle")) ||
            !validReadings(vm["readings"].toString()) ||
            vm["version"].toInt() != 1 ||
            vm["program"].toString().size() != 64 || vm["step"].toInt(-1) < 0 ||
            vm["step"].toInt() > 1000000 ||
            vm["path"].toString().size() != 16 ||
            vm["image"].toString().isEmpty() ||
            vm["image"].toString().size() > 6000000)
          return false;
      }
      if (e.contains("variables")) {
        if (!e.value("variables").isObject())
          return false;
        auto vars = e.value("variables").toObject();
        if (vars.size() > 1024)
          return false;
        for (auto v : vars)
          if (!v.isString())
            return false;
      }
      previous = seq;
      time = ms;
    }
    events = std::move(incoming);
    program = obj.value("program").toString();
    return true;
  }

  State stateAt(int index) const {
    State values;
    if (index < 0 || index >= events.size())
      return values;
    // Walk backwards so the newest available value wins. Never infer values
    // across gaps or apply a recycled process ID's old variables.
    QSet<int> unavailable;
    for (int i = index; i >= 0; --i) {
      const auto &e = events.at(i);
      auto kind = e["kind"].toString();
      if (kind == "gap")
        break;
      if (kind == "created" || kind == "ended")
        unavailable.insert(e["pid"].toInt());
      if (delta(kind)) {
        int owner = e["ownerPid"].toInt();
        auto id = key(owner, e["variable"].toString());
        if (!unavailable.contains(owner) && !values.contains(id))
          values[id] = e["after"].toString();
      }
      if (e.contains("variables")) {
        int pid = e["pid"].toInt();
        auto vars = e["variables"].toObject();
        for (auto it = vars.begin(); it != vars.end(); ++it) {
          int owner = it.key().startsWith("global.") ? 0 : pid;
          auto id = key(owner, it.key());
          if (!unavailable.contains(owner) && !values.contains(id))
            values[id] = it.value().toString();
        }
      }
    }
    // Earlier v1 recordings only include changes, without full snapshots.
    unavailable.clear();
    for (int i = index + 1; i < events.size(); ++i) {
      const auto &e = events.at(i);
      auto kind = e["kind"].toString();
      if (kind == "gap")
        break;
      if (kind == "created" || kind == "ended")
        unavailable.insert(e["pid"].toInt());
      if (!delta(kind))
        continue;
      int owner = e["ownerPid"].toInt();
      auto id = key(owner, e["variable"].toString());
      if (!unavailable.contains(owner) && !values.contains(id))
        values[id] = e["before"].toString();
    }
    return values;
  }
};
} // namespace Bennu
