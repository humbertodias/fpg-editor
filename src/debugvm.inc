// The recording supplies a bounded statement number and comparison data.
// Only the locally compiled, already running program is eligible for replay.
bool BennuPanel::Machine::read(const QStringList &fields) {
  auto type = fields.value(1);
  if (type == "READS") {
    readings = fields.value(2);
  } else if (type == "MORE_READS") {
    if (readings.size() <= 32768 * 16)
      readings += fields.value(2);
  } else if (type == "VM") {
    step = fields.value(2).toInt();
    path = fields.value(3);
    previous = fields.value(4);
  } else if (type == "BUNDLE") {
    bundle.clear();
    bundleSize = fields.value(3).toInt();
    if (bundleSize < 1 || bundleSize > 12 * 1024 * 1024)
      bundleSize = 0;
  } else if (type == "PART") {
    auto part = QByteArray::fromHex(fields.value(2).toLatin1());
    if (bundle.size() + part.size() <= bundleSize)
      bundle += part;
    else
      bundleSize = 0;
  } else if (type == "MVM") {
    if (image.size() < 4194304)
      image += QByteArray::fromHex(fields.value(2).toLatin1());
  } else if (type == "MEND") {
    complete =
        (bundleSize == -1 || (bundleSize > 0 && bundle.size() == bundleSize)) &&
        image.startsWith("BVM1") && image.size() == fields.value(2).toInt();
    if (!complete)
      image.clear();
  } else
    return false;
  return true;
}

QJsonObject BennuPanel::Machine::snapshot(QString programId) const {
  if (!complete)
    return {};
  QJsonObject vm{{"version", 2},
          {"program", programId},
          {"clock", buildClock},
          {"readings", readings},
          {"bundle", QString::fromLatin1(bundle.toBase64())},
          {"points", points.join(";")},
          {"step", step},
          {"path", path},
          {"image", QString::fromLatin1(qCompress(image, 6).toBase64())}};
  vm["checksum"] = Bennu::Replay::checksum(vm);
  return vm;
}

bool BennuPanel::compatible(const QJsonObject &vm) const {
  return paused && debugging && !programId.isEmpty() &&
         vm["program"] == programId && (vm["version"] == 1 || vm["version"] == 2) &&
         vm["step"].toInt() > 0 && vm["step"].toInt() <= 1000000 &&
         vm["path"].toString().size() == 16 &&
         (!vm["image"].toString().isEmpty() || vm["image"].isArray());
}

void BennuPanel::rebuildVm(QJsonObject target, bool backward) {
  if (!paused || !trial.target.isEmpty())
    return;
  if (target.contains("image") &&
      (!compatible(target) || !Bennu::Replay::intact(target))) {
    message(loc("Invalid debug session.") + "\n" +
            loc("VM replay failed. Original state preserved."));
    return;
  }
  auto clock = target.value("clock").toString(machine.buildClock);
  if (!clock.isEmpty() &&
      (clock.size() != 19 ||
       !QRegularExpression(
            "^[0-9]{4}/[0-9]{2}/[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}$")
            .match(clock)
            .hasMatch()))
    return;
  auto readings = target.value("readings").toString(machine.readings);
  if (!Bennu::Replay::validReadings(readings))
    return;
  if (!Bennu::Replay::validBundle(target.value("bundle")))
    return;
  trial.state.readings = readings;
  auto rules = backward
                   ? machine.points.join(";")
                   : target.value("points").toString(machine.points.join(";"));
  if (!Bennu::Replay::validPoints(rules))
    return;
  trial.target = target;
  trial.target["rearm"] = rules;
  trial.state.buildClock = clock;
  trial.backward = backward;
  paused = false;
  trialTimeout.start(30000);
#ifdef Q_OS_WASM
  EM_ASM({ globalThis.fpgBennu.stop.trial(); });
#else
  QFile program(temp->filePath("program.dcb"));
  if (!program.open(QIODevice::ReadOnly) || program.readAll() != dcb)
    return finishTrial(false);
  candidateDir = std::make_unique<QTemporaryDir>();
  if (!candidateDir->isValid())
    return finishTrial(false);
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("FPG_REPLAY_DIR", candidateDir->path());
  if (game && !game->prepare(candidateDir->filePath("player.bin"), env)) {
    trial.failure = loc("Cannot initialize the game preview.");
    return finishTrial(false);
  }
  candidate = new QProcess(this);
  candidate->setProcessEnvironment(env);
  candidate->setWorkingDirectory(folder);
  connect(candidate, &QProcess::errorOccurred, this,
          [this] {
            trial.failure = candidate->program() + " • " + candidate->errorString();
            finishTrial(false);
          });
  connect(candidate, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
          this, [this] { finishTrial(false); });
  connect(candidate, &QProcess::readyReadStandardOutput, this, [this] {
    trial.pending += candidate->readAllStandardOutput();
    while (candidate) {
      auto end = trial.pending.indexOf('\n');
      if (end < 0)
        break;
      auto line = trial.pending.left(end);
      trial.pending.remove(0, end + 1);
      trialLine(QString::fromUtf8(line).remove('\r'));
    }
  });
  candidate->start(process->program(), process->arguments());
#endif
}

void BennuPanel::trialLine(QString text) {
  if (trial.target.isEmpty() || !text.startsWith("@dbg\t"))
    return;
  if (text.startsWith("@dbg\tBARRIER\t")) {
    trial.failure = loc("VM restore unavailable") + " • " + text.section('\t', 3, 3);
    return;
  }
  if (text.startsWith("@dbg\tZ") || text.startsWith("@dbg\tFAULT")) {
    if (trial.failure.isEmpty())
      trial.failure = text.startsWith("@dbg\tFAULT") ?
        loc("Runtime exception") + " • " + loc(text.section('\t', 2, 2)) :
        loc("Invalid debug session.") + " (" + text.section('\t', 2, 2) + ")";
    return finishTrial(false);
  }
  if (!trial.seeking) {
    if (text != "@dbg\tE")
      return;
    trial.seeking = true;
    QByteArray request;
    auto bundle =
        QByteArray::fromBase64(trial.target["bundle"].toString().toLatin1());
    for (qsizetype i = 0; i < bundle.size(); i += 16384) {
      request += "x ";
      request += bundle.mid(i, 16384).toHex();
      request += '\n';
    }
    request += QByteArray("z ") +
               QByteArray::number(trial.target["step"].toInt()) + " " +
               trial.state.buildClock.toLatin1() + "\t" +
               trial.state.readings.toLatin1() + "\t" +
               trial.target["rearm"].toString().toUtf8() + "\n";
#ifdef Q_OS_WASM
    EM_ASM(
        { globalThis.fpgBennu.stop.seek(UTF8ToString($0)); },
        request.constData());
#else
    candidate->write(request);
#endif
    return;
  }
  auto fields = text.split('\t');
  if (trial.state.read(fields)) {
#ifndef Q_OS_WASM
    if (fields.value(1) == "MEND")
      trial.state.image.replace(temp->path().toUtf8(), "<session>");
#endif
    return;
  }
  if (fields.value(1) == "T")
    return;
  if (text != "@dbg\tE") {
    if (trial.lines.size() > 20000)
      return finishTrial(false);
    trial.lines.append(text);
    return;
  }
  auto expected = trial.target;
  bool ok = trial.state.complete &&
            trial.state.step == expected["step"].toInt() &&
            trial.state.path == expected["path"].toString();
  if (expected.contains("image"))
    ok = ok && trial.state.snapshot(programId)["image"] == expected["image"];
  if (!expected["bundle"].toString().isEmpty())
    ok = ok && trial.state.bundle.toBase64() ==
                   expected["bundle"].toString().toLatin1();
  if (!ok)
    trial.failure = loc("The replay diverged from the snapshot.");
  finishTrial(ok);
}

void BennuPanel::finishTrial(bool success) {
  if (trial.target.isEmpty())
    return;
  trialTimeout.stop();
  auto result = std::exchange(trial, Trial{});
#ifdef Q_OS_WASM
  EM_ASM(
      { globalThis.fpgBennu ?.stop ?.resolveTrial(Boolean($0)); },
      int(success));
#else
  if (game) {
    if (success)
      game->activate(false);
    else
      game->discardPending();
  }
  auto discard = success ? process : candidate;
  if (discard) {
    discard->disconnect(this);
    if (discard->state() == QProcess::NotRunning)
      discard->deleteLater();
    else {
      connect(discard,
              qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
              discard, &QObject::deleteLater);
      discard->kill();
    }
  }
  if (success) {
    candidate->disconnect(this);
    pending.clear();
    replayDir = std::move(candidateDir);
    bindProcess(candidate);
  }
  candidateDir.reset();
  candidate = nullptr;
#endif
  if (!success) {
    paused = active;
    if (active) {
      auto detail = loc("VM replay failed. Original state preserved.");
      if (!result.failure.isEmpty())
        detail += "\n" + result.failure;
      message(detail);
    }
    return;
  }
  faulted = false;
  machine = std::move(result.state);
  if (!result.backward && result.target.contains("image"))
    pinned = result.target;
  reverseEvent = "reverse";
  reason = loc(result.backward ? "Step back" : "Restore VM");
  session.add("gap", {{"detail", reason}});
  for (const auto &line : result.lines)
    debugEvent(line);
  debugEvent("@dbg\tE");
}
