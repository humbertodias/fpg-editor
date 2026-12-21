#pragma once
#include <QtCore>

namespace Bennu {
// An independent copy of the last debug run. Never retain live interpreter
// pointers or editor widgets in historical records.
struct DebugSession {
  static constexpr int capacity = 4096;
  QQueue<QJsonObject> events;
  QJsonObject metadata;
  QElapsedTimer clock;
  qint64 sequence = 0;
  bool recording = false;
  QString program;
  QQueue<qint64> snapshots;
  qsizetype vmBytes = 0;
  static qsizetype vmSize(const QJsonObject &event) {
    auto vm = event["vm"].toObject();
    return vm["image"].toString().size() + vm["readings"].toString().size() +
           vm["bundle"].toString().size();
  }

  void begin(QString source, QStringList watches) {
    program = source;
    sequence = 0;
    events.clear();
    snapshots.clear();
    vmBytes = 0;
    clock.start();
    recording = true;
    metadata = {{"format", "fpg-editor.bennugd.debug"},
                {"version", 1},
                {"program", program},
                {"startedUtc",
                 QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
                {"status", "running"},
                {"watches", QJsonArray::fromStringList(watches)},
                {"traceGaps", 0},
                {"variableLimitReached", false}};
  }
  void add(QString kind, QJsonObject event = {}) {
    if (!recording)
      return;
    event["seq"] = ++sequence;
    event["ms"] = clock.elapsed();
    event["kind"] = kind;
    if (kind == "gap")
      metadata["traceGaps"] = metadata.value("traceGaps").toInt() + 1;
    if (kind == "limit")
      metadata["variableLimitReached"] = true;
    if (events.size() >= capacity)
      vmBytes -= vmSize(events.dequeue());
    vmBytes += vmSize(event);
    if (vmBytes > 23 * 1024 * 1024) {
      for (auto &old : events) {
        vmBytes -= vmSize(old);
        old.remove("vm");
        if (vmBytes <= 23 * 1024 * 1024)
          break;
      }
    }
    events.enqueue(event);
    if (event.contains("variables")) {
      snapshots.enqueue(sequence);
      if (snapshots.size() > 64) {
        auto old = snapshots.dequeue() - (sequence - events.size() + 1);
        if (old >= 0) {
          events[old].remove("variables");
          vmBytes -= vmSize(events[old]);
          events[old].remove("vm");
          events[old].insert("partial", true);
        }
      }
    }
  }
  void end(QString status) {
    if (!recording)
      return;
    add(status);
    recording = false;
    metadata["status"] = status;
    metadata["durationMs"] = clock.elapsed();
  }
  void trace(const QStringList &fields) {
    auto kind = fields.value(2);
    QJsonObject e{{"pid", fields.value(3).toInt()},
                  {"process", fields.value(4)}};
    if (fields.value(6).toInt() > 0) {
      e["file"] = fields.value(5);
      e["line"] = fields.value(6).toInt();
    }
    if (kind == "created" || kind == "observed")
      e["parentPid"] = fields.value(7).toInt();
    if (kind == "change" || kind == "edit" || kind == "restore") {
      e["ownerPid"] = fields.value(7).toInt();
      e["variable"] = fields.value(8);
    }
    if (kind == "change" || kind == "edit" || kind == "restore" ||
        kind == "state") {
      e["before"] = fields.value(9);
      e["after"] = fields.value(10);
    }
    add(kind, e);
  }
  QByteArray json() const {
    if (metadata.isEmpty())
      return {};
    auto result = metadata;
    result["droppedEvents"] = sequence - events.size();
    QJsonArray array;
    for (const auto &event : events)
      array.append(event);
    result["events"] = array;
    return QJsonDocument(result).toJson();
  }
};
} // namespace Bennu
