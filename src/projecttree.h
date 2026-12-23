#pragma once
#include "language.h"
#include <QtWidgets>

namespace ProjectTree {
inline bool code(const QString &path) {
  return path.endsWith(".prg", Qt::CaseInsensitive) ||
         path.endsWith(".inc", Qt::CaseInsensitive);
}
inline bool editable(const QString &path) {
  static const QRegularExpression pattern(
      "\\.(prg|inc|(map|fpg|fnt|fnx)(\\.gz)?)$",
      QRegularExpression::CaseInsensitiveOption);
  return path.contains(pattern);
}
inline void select(QTreeWidget *tree, const QString &path) {
  if (path.isEmpty())
    return;
  for (QTreeWidgetItemIterator it(tree); *it; ++it)
    if ((*it)->data(0, Qt::UserRole).toString() == path) {
      tree->setCurrentItem(*it);
      tree->scrollToItem(*it);
      break;
    }
}
inline void populate(QTreeWidget *tree, const QStringList &paths,
                     const QString &entry, const QString &selected) {
  tree->clear();
  QSet<QString> parents;
  for (const auto &path : paths)
    for (int i = path.indexOf('/'); i >= 0 && i + 1 < path.size();
         i = path.indexOf('/', i + 1))
      parents.insert(path.left(i + 1));
  for (bool source : {true, false}) {
    auto section =
        new QTreeWidgetItem(tree, {loc(source ? "Code" : "Assets").toUpper()});
    section->setFlags(Qt::ItemIsEnabled);
    section->setForeground(0, QColor("#95abcc"));
    auto font = section->font(0);
    font.setBold(true);
    font.setLetterSpacing(QFont::AbsoluteSpacing, 1);
    section->setFont(0, font);
    QHash<QString, QTreeWidgetItem *> dirs;
    dirs.insert("", section);
    for (const auto &path : paths) {
      bool isCode = path.startsWith("code/", Qt::CaseInsensitive) ||
                    (code(path) && !path.startsWith("assets/", Qt::CaseInsensitive));
      if (source != isCode || parents.contains(path))
        continue;
      QString prefix;
      auto parts = path.split('/', Qt::SkipEmptyParts);
      for (int i = 0; i < parts.size(); ++i) {
        auto parent = dirs.value(prefix);
        bool folder = i + 1 < parts.size() || path.endsWith('/');
        prefix += parts[i] + (folder ? "/" : "");
        if (dirs.contains(prefix))
          continue;
        auto item = new QTreeWidgetItem(parent, {parts[i]});
        dirs.insert(prefix, item);
        item->setData(0, Qt::UserRole, prefix);
        item->setToolTip(0, prefix);
        if (folder)
          item->setIcon(0, tree->style()->standardIcon(QStyle::SP_DirIcon));
        else {
          QPixmap icon(18, 18);
          icon.fill(Qt::transparent);
          QPainter painter(&icon);
          auto name = path.toLower();
          if (name.endsWith(".gz"))
            name.chop(3);
          bool map = name.endsWith(".map"), fpg = name.endsWith(".fpg");
          painter.setPen(QColor(source ? "#80adff"
                                : map  ? "#6fddcb"
                                : fpg  ? "#cda1ff"
                                       : "#ffc781"));
          auto f = tree->font();
          f.setBold(true);
          f.setPixelSize(12);
          painter.setFont(f);
          painter.drawText(icon.rect(), Qt::AlignCenter,
                           source           ? "{}"
                           : map            ? "M"
                           : fpg            ? "▦"
                           : editable(path) ? "Aa"
                                            : "•");
          painter.end();
          item->setIcon(0, icon);
        }
        if (prefix == entry) {
          auto f = item->font(0);
          f.setBold(true);
          item->setFont(0, f);
        }
      }
    }
  }
  tree->expandToDepth(1);
  select(tree, selected);
}
inline void setup(QTreeWidget *tree, std::function<void(QString)> open) {
  tree->setObjectName("projectFiles");
  Language::onChange(tree, [tree] {
    if (tree->topLevelItemCount() == 2) {
      tree->topLevelItem(0)->setText(0, loc("Code").toUpper());
      tree->topLevelItem(1)->setText(0, loc("Assets").toUpper());
    }
  });
  tree->setHeaderHidden(true);
  tree->setIndentation(13);
  tree->setUniformRowHeights(true);
  tree->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
  auto activate = [tree, open](QTreeWidgetItem *item) {
    if (item && tree->currentItem() == item)
      open(item->data(0, Qt::UserRole).toString());
  };
  QObject::connect(tree, &QTreeWidget::itemClicked, tree, activate);
  QObject::connect(tree, &QTreeWidget::itemActivated, tree, activate);
}
} // namespace ProjectTree
