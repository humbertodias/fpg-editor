#pragma once
#include "fpg.h"
#include <QtWidgets>

namespace Animation {
struct Playback {
  int ms = 125;
  bool loop = true;
  QList<int> rows;
};
struct Grid {
  int width = 1, height = 1, columns = 1, count = 1, margin = 0, gap = 0;
  QSize size() const;
  QRect cell(int frame) const;
  bool fits(QSize image) const;
};
QList<int> parse(const Archive &doc, QString text);
QString codes(const Archive &doc, const QList<int> &rows);
QImage sheet(const Archive &doc, const Playback &play, Grid grid);
Grid detect(const QImage &image, Playback &play);
bool split(Archive &doc, const QImage &image, Grid grid, QString name);
void edit(QWidget *parent, const Archive &doc, Playback play,
          std::function<void(Playback)> apply);
void importSheet(QWidget *parent, Archive &doc,
                 std::function<void(Bytes, Playback)> imported);
} // namespace Animation
