#pragma once
#include "language.h"
#include <QLabel>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <algorithm>

// Marks a document tab with the compression of the bytes last read or
// written, opposite the close button so both stay usable.
inline void tagCompression(QTabWidget *tabs, QWidget *page, bool gzip) {
  const int index = tabs ? tabs->indexOf(page) : -1;
  if (index < 0)
    return;
  auto bar = tabs->tabBar();
  const auto close = QTabBar::ButtonPosition(bar->style()->styleHint(
      QStyle::SH_TabBar_CloseButtonPosition, nullptr, bar));
  const auto side =
      close == QTabBar::LeftSide ? QTabBar::RightSide : QTabBar::LeftSide;
  auto tag = qobject_cast<QLabel *>(bar->tabButton(index, side));
  const bool fresh = !tag || tag->objectName() != "compressionTag";
  if (!fresh && tag->property("gzip").toBool() == gzip)
    return;
  if (fresh) {
    tag = new QLabel;
    tag->setObjectName("compressionTag");
    tag->setForegroundRole(QPalette::PlaceholderText);
  }
  tag->setProperty("gzip", gzip);
  auto refresh = [bar, tag, side] {
    const bool packed = tag->property("gzip").toBool();
    tag->setText(loc(packed ? "gzip" : "no gzip"));
    tag->setToolTip(loc(packed ? "Compressed with gzip" : "Not compressed"));
    // Equal widths keep the tab steady when the state changes.
    const auto metrics = tag->fontMetrics();
    tag->setFixedWidth(std::max(metrics.horizontalAdvance(loc("gzip")),
                                metrics.horizontalAdvance(loc("no gzip"))) +
                       8);
    for (int i = 0; i < bar->count(); ++i)
      if (bar->tabButton(i, side) == tag) {
        // Setting the button again makes the bar measure the tab anew.
        bar->setTabButton(i, side, nullptr);
        bar->setTabButton(i, side, tag);
        tag->show();
      }
  };
  if (fresh) {
    bar->setTabButton(index, side, tag);
    Language::onChange(tag, refresh);
  }
  refresh();
}
