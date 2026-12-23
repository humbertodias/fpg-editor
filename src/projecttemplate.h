#pragma once
#include <QtCore>

namespace ProjectTemplate {
inline const QStringList directories = {"code", "assets"};
inline const QByteArray mainSource = R"prg(program starter;
import "mod_video";
import "mod_key";
import "mod_map";
import "mod_text";
import "mod_say";

begin
    set_mode(320, 240, 16);
    set_fps(30, 0);
    set_text_color(rgb(230, 245, 255));
    write(0, 160, 120, ALIGN_CENTER, "Hello from div-ide!");
    say("Hello from div-ide!");
    while (!key(_esc))
        frame;
    end
end
)prg";

#ifndef Q_OS_WASM
inline bool create(const QDir &parent, const QString &name) {
  const auto dest = parent.absoluteFilePath(name);
  if (QFileInfo::exists(dest) || QFileInfo(dest).isSymLink())
    return false;
  QTemporaryDir staging(parent.absoluteFilePath(".div-ide-XXXXXX"));
  if (!staging.isValid())
    return false;
  for (const auto &folder : directories)
    if (!QDir(staging.path()).mkdir(folder))
      return false;
  QFile file(staging.filePath("main.prg"));
  if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
      file.write(mainSource) != mainSource.size() || !file.flush())
    return false;
  file.close();
  if (!QDir().rename(staging.path(), dest))
    return false;
  staging.setAutoRemove(false);
  return true;
}
#endif
} // namespace ProjectTemplate
