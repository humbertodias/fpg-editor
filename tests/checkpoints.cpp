#include "../src/debugreplay.h"
#include <iostream>
using namespace Bennu;

#define VERIFY(x)                                                              \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << ": " #x "\n";                                   \
      return 1;                                                                \
    }                                                                          \
  } while (false)

static QJsonObject checkpoint(int i) {
  // A shared resource archive with a changing region, a growing input log,
  // and a distinct VM image at each pause.
  QByteArray bytes(49152, 'a');
  bytes.replace(24000, 4, QByteArray::number(i).rightJustified(4, '0'));
  QJsonObject vm{{"version", 2},
          {"program", QString(64, 'a')},
          {"clock", ""},
          {"step", i},
          {"path", QString::number(i, 16).rightJustified(16, '0')},
          {"readings", QString(16 * i, 'b')},
          {"bundle", QString::fromLatin1(bytes.toBase64())},
          {"image", QString::fromLatin1(qCompress(bytes).toBase64())}};
  vm["checksum"] = Replay::checksum(vm);
  return vm;
}

// Exercise the same history and import code with frames captured from bgdi.
static int verifyFrames(const char *path) {
  QFile file(QString::fromLocal8Bit(path));
  VERIFY(file.open(QIODevice::ReadOnly));
  const auto frames = QJsonDocument::fromJson(file.readAll()).array();
  VERIFY(frames.size() == 3);
  DebugSession history;
  history.begin("main.prg", {});
  qsizetype full = 0;
  for (const auto &frame : frames) {
    auto vm = frame.toObject();
    full += DebugDelta::size(vm);
    history.add("snapshot", {{"vm", vm}, {"variables", QJsonObject{}}});
  }
  Replay replay;
  VERIFY(replay.load(history.json()));
  for (int i = 0; i < frames.size(); ++i)
    VERIFY(DebugDelta::at(replay.events, i) == frames[i].toObject());
  std::cout << "Game history: " << history.vmBytes << " encoded bytes vs "
            << full << " full\n";
  VERIFY(history.vmBytes < full);
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 2)
    return verifyFrames(argv[1]);
  DebugSession session;
  session.begin("game.prg", {});
  qsizetype full = 0;
  for (int i = 1; i <= 80; ++i) {
    const auto vm = checkpoint(i);
    session.add("statement");
    session.add("pause", {{"vm", vm}, {"variables", QJsonObject{}}});
    if (i > 16)
      full += DebugDelta::size(vm);
  }
  VERIFY(session.vmBytes > 0 && session.vmBytes < full / 4);
  std::cout << "64 snapshots: " << session.vmBytes << " encoded bytes vs "
            << full << " full\n";
  Replay replay;
  VERIFY(replay.load(session.json()));
  for (int i = 1; i <= 80; i++) {
    auto vm = DebugDelta::at(replay.events, 2 * i - 1);
    VERIFY(i <= 16 ? vm.isEmpty() : vm == checkpoint(i));
  }
  VERIFY(!replay.events.last().value("vm").toObject().contains("baseSeq"));
  // Crossing the ring boundary drops only old deltas, never their base.
  for (int i = 0; i < DebugSession::capacity - 11; i++)
    session.add("statement");
  VERIFY(replay.load(session.json()));
  VERIFY(DebugDelta::at(replay.events, 0) == checkpoint(75));
  auto obj = QJsonDocument::fromJson(session.json()).object();
  auto events = obj["events"].toArray();
  auto event = events.first().toObject();
  auto vm = event["vm"].toObject();
  VERIFY(vm.contains("baseSeq"));
  auto invalid = [&](QJsonObject broken) {
    event["vm"] = broken;
    events[0] = event;
    obj["events"] = events;
    return !replay.load(QJsonDocument(obj).toJson());
  };
  auto bad = vm;
  bad["step"] = 74;
  VERIFY(invalid(bad));
  bad = vm;
  bad.remove("checksum");
  VERIFY(invalid(bad));
  bad = vm;
  bad["baseSeq"] = event["seq"];
  VERIFY(invalid(bad));
  bad["baseSeq"] = 999999;
  VERIFY(invalid(bad));
  bad = vm;
  bad["bundle"] = QJsonArray{65536, 1, ""};
  VERIFY(invalid(bad));
  bad["bundle"] = QJsonArray{-1, 0, ""};
  VERIFY(invalid(bad));
  // Invalid imports must not invalidate the last good recording.
  VERIFY(DebugDelta::at(replay.events, 0) == checkpoint(75));
  // Exceed the byte limit before the event count limit. An independent
  // latest snapshot must survive even when large older groups are evicted.
  session.begin("large.prg", {});
  for (int i = 1; i <= 5; ++i) {
    auto vm = checkpoint(i);
    vm["bundle"] = QString(5 * 1024 * 1024, QChar('A' + i));
    session.add("pause", {{"vm", vm}, {"variables", QJsonObject{}}});
  }
  VERIFY(session.vmBytes <= 23 * 1024 * 1024);
  VERIFY(!session.events.first().contains("vm"));
  VERIFY(DebugDelta::at(session.events, 4)["step"].toInt() == 5);
  session.begin("other.prg", {});
  session.add("pause", {{"vm", checkpoint(1)}});
  VERIFY(session.metadata["version"].toInt() == 1 &&
         replay.load(session.json()));
  VERIFY(DebugDelta::at(replay.events, 0) == checkpoint(1));
}
