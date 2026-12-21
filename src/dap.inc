// Each adapter owns its sequence, input buffer and launch state, including
// the speculative process used to validate a restored VM before swapping it.
static void dapRequest(QObject *child, QString command, QJsonObject args = {}) {
  int seq = child->property("dapSeq").toInt() + 1;
  child->setProperty("dapSeq", seq);
  auto bytes = QJsonDocument(QJsonObject{{"seq", seq},
                                         {"type", "request"},
                                         {"command", command},
                                         {"arguments", args}})
                   .toJson(QJsonDocument::Compact);
#ifdef Q_OS_WASM
  EM_ASM(
      {
        globalThis.fpgBennu.stop.request(Boolean($0),
                                         JSON.parse(UTF8ToString($1)));
      },
      int(child->property("replay").toBool()), bytes.constData());
#else
  static_cast<QProcess *>(child)->write(
      "Content-Length: " + QByteArray::number(bytes.size()) + "\r\n\r\n" +
      bytes);
#endif
}

static void dapInitialize(QObject *child) {
  child->setProperty("dapExit", -1);
  child->setProperty("dapSeq", 0);
  child->setProperty("sources", QJsonObject{});
  dapRequest(child, "initialize",
             {{"adapterID", "bennugd"},
              {"clientID", "div-ide"},
              {"linesStartAt1", true},
              {"columnsStartAt1", true},
              {"pathFormat", "path"}});
}
#ifdef Q_OS_WASM
void BennuPanel::webAdapter(bool replay, const QByteArray &packet) {
  auto channel = replay ? candidate : process;
  if (!channel)
    return;
  if (packet.isEmpty())
    dapInitialize(channel);
  else
    adapterPacket(channel, QJsonDocument::fromJson(packet).object());
}
#else
static void closeAdapter(QProcess *child) {
  if (!child->property("dap").toBool()) {
    child->kill();
    return;
  }
  if (child->property("closing").toBool())
    return;
  child->setProperty("closing", true);
  dapRequest(child, "disconnect", {{"terminateDebuggee", true}});
  child->closeWriteChannel();
  auto generation = child->property("dapSeq");
  QTimer::singleShot(2500, child, [child, generation] {
    if (child->property("closing").toBool() &&
        child->property("dapSeq") == generation)
      child->kill();
  });
}

void BennuPanel::startAdapter(QProcess *child, QString adapter,
                              QString runtime) {
  child->setProperty("dap", true);
  child->setProperty("closing", false);
  child->setProperty("runtime", runtime);
  child->setProcessChannelMode(QProcess::SeparateChannels);
  child->start(adapter, QStringList());
  dapInitialize(child);
}

void BennuPanel::readAdapter(QProcess *child, QByteArray &buffer) {
  buffer += child->readAllStandardOutput();
  auto fail = [&](QString error) {
    if (child == candidate) {
      trial.failure = error;
      finishTrial(false);
    } else {
      log(error);
      closeAdapter(child);
    }
  };
  while (child == candidate || child == process) {
    auto end = buffer.indexOf("\r\n\r\n");
    if (end < 0 && buffer.size() <= 4096)
      return;
    if (end < 0 || end > 4096)
      return fail("bgdi-dap: invalid header");
    auto header = buffer.left(end);
    auto length = header.mid(15).trimmed().toLongLong();
    if (!header.startsWith("Content-Length:") || length <= 0 ||
        length > 64 * 1024 * 1024)
      return fail("bgdi-dap: invalid Content-Length");
    if (buffer.size() < end + 4 + length)
      return;
    auto packet = QJsonDocument::fromJson(buffer.mid(end + 4, length)).object();
    buffer.remove(0, end + 4 + length);
    if (packet.isEmpty())
      return fail("bgdi-dap: invalid JSON");
    if (child->property("closing").toBool())
      continue;
    adapterPacket(child, packet);
  }
}
#endif

void BennuPanel::adapterPacket(QObject *child, const QJsonObject &packet) {
  auto fail = [&](QString error) {
    if (child == candidate) {
      trial.failure = error;
      finishTrial(false);
    } else {
      log(error);
#ifdef Q_OS_WASM
      EM_ASM({ globalThis.fpgBennu.stop.finish(-1); });
#else
      closeAdapter(process);
#endif
    }
  };
  auto body = packet["body"].toObject();
  if (packet["type"] == "response") {
    if (!packet["success"].toBool())
      return fail("bgdi-dap: " + packet["message"].toString());
    if (packet["command"] == "initialize") {
      if (body["bennuStudio"].toInt() != 1)
        return fail(
            loc("Update bgdi-dap to the version bundled with div-ide."));
      dapRequest(child, "launch",
                 {
#ifdef Q_OS_WASM
                     {"program", "program.dcb"},
#else
                     {"program", temp->filePath("program.dcb")},
                     {"cwd", folder},
                     {"interpreter", child->property("runtime").toString()},
#endif
                     {"embedded", game != nullptr},
                     {"stopOnEntry", true},
                     {"bennuStudio", 1}});
    }
    return;
  }
  auto event = packet["event"].toString();
  if (event == "initialized")
    dapRequest(child, "configurationDone");
  else if (event == "output" && child == process) {
    auto text = body["output"].toString();
    if (text.endsWith('\n'))
      text.chop(1);
    log(text);
  } else if (event == "exited")
    child->setProperty("dapExit", body["exitCode"].toInt(-1));
  else if (event == "terminated") {
    if (child == candidate)
      return finishTrial(false);
#ifdef Q_OS_WASM
    EM_ASM(
        { globalThis.fpgBennu.stop.finish($0); },
        child->property("dapExit").toInt());
#else
    closeAdapter(process);
#endif
  } else if (event == "bennu/telemetry" || event == "stopped") {
    const bool replay = child == candidate;
    auto deliver = [&](QStringList row) {
      row.prepend({});
      if (replay)
        trialRecord(row);
      else
        debugRecord(row);
    };
    auto records = body["records"].toArray();
    for (auto row : records) {
      deliver(row.toVariant().toStringList());
      if (replay && child != candidate)
        return;
    }
    if (event != "stopped")
      return;
    auto view = body["bennu"].toObject();
    auto number = [](QJsonValue v) { return QString::number(v.toInt()); };
    if (body["reason"] == "exception") {
      deliver({"FAULT", body["text"].toString()});
      if (replay && child != candidate)
        return;
    } else if (body["reason"] == "breakpoint")
      deliver({"H"});
    else if (body["reason"] == "pause")
      deliver({"M"});
    if (view.contains("line")) {
      deliver({"B", view["source"].toObject()["path"].toString(),
               number(view["line"])});
      deliver({"C", number(body["threadId"]), number(view["rootId"]),
               number(view["selectedId"])});
      for (auto value : view["threads"].toArray()) {
        auto t = value.toObject();
        deliver(
            {"P", t["name"].toString(), number(t["id"]), number(t["status"])});
      }
      for (auto value : view["stackFrames"].toArray()) {
        auto f = value.toObject();
        deliver({"F", f["name"].toString(), number(f["id"]),
                 f["source"].toObject()["path"].toString(), number(f["line"])});
      }
      for (auto row : view["metadata"].toArray())
        deliver(row.toVariant().toStringList());
      for (auto value : view["variables"].toArray()) {
        auto v = value.toObject();
        deliver({"V", v["scope"].toString(), v["name"].toString(),
                 v["value"].toString()});
      }
    }
    deliver({"E"});
    if (replay && child != candidate)
      return;
  }
}
