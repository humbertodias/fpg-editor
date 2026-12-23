#pragma once
#include <QtWidgets>
#include <climits>
#include <functional>
#include <vector>

// Use pointer positions for internal drags so the same interaction works on
// desktop and on WebAssembly without running a nested native drag loop.
class SpriteList final : public QListWidget {
  QPoint origin, last;
  bool armed = false, dragging = false;
  QList<int> picked;
  QPointer<QFrame> indicator;
  QTimer scroll;
  int direction = 0;

  void mark(QWidget *parent, QRect rect) {
    if (!indicator) {
      indicator = new QFrame(window());
      indicator->setAttribute(Qt::WA_TransparentForMouseEvents);
      indicator->setStyleSheet(
          "background:rgba(32,144,240,64); border:2px solid #208FE8;");
    }
    indicator->setGeometry(
        QRect(parent->mapTo(window(), rect.topLeft()), rect.size()));
    indicator->show();
    indicator->raise();
  }
  int position(QPoint global, bool draw) {
    auto p = viewport()->mapFromGlobal(global);
    if (!viewport()->rect().contains(p))
      return -1;
    bool icons = viewMode() == IconMode;
    int r = indexAt(p).row();
    if (!count())
      return -1;
    // Icon cells contain empty space outside the icon and label. Snap that
    // space to the closest cell, not to the end of the entire archive.
    if (r < 0 && icons) {
      int best = INT_MAX;
      for (int i = 0; i < count(); ++i) {
        auto rect = visualItemRect(item(i));
        int distance = (p - rect.center()).manhattanLength();
        if (distance < best) {
          best = distance;
          r = i;
        }
      }
    }
    if (r < 0)
      r = count() - 1;
    auto rect = visualItemRect(item(r));
    bool after =
        icons ? p.x() >= rect.center().x() : p.y() >= rect.center().y();
    if (icons && p.y() > visualItemRect(item(count() - 1)).bottom()) {
      r = count() - 1;
      rect = visualItemRect(item(r));
      after = true;
    }
    if (draw) {
      if (icons)
        mark(viewport(), {after ? rect.right() - 2 : rect.left(), rect.y(), 3,
                          rect.height()});
      else
        mark(viewport(), {0, after ? rect.bottom() - 2 : rect.top(),
                          viewport()->width(), 3});
    }
    return r + int(after);
  }
  void track(QPoint global) {
    last = global;
    int slot = position(global, true);
    int y = viewport()->mapFromGlobal(global).y();
    direction = slot < 0                         ? 0
                : y < 18                         ? -1
                : y >= viewport()->height() - 18 ? 1
                                                 : 0;
    if (direction && !scroll.isActive())
      scroll.start(90);
    if (!direction)
      scroll.stop();
    bool valid = slot >= 0;
    if (!valid && target) {
      auto tab = target(global);
      if (tab.first) {
        mark(tab.first, tab.second);
        valid = true;
      }
    }
    if (!valid && indicator)
      indicator->hide();
    viewport()->setCursor(valid ? Qt::ClosedHandCursor : Qt::ForbiddenCursor);
  }
  void cancel() {
    if (dragging)
      setState(NoState);
    armed = dragging = false;
    scroll.stop();
    viewport()->unsetCursor();
    if (indicator)
      indicator->hide();
  }

protected:
  void mousePressEvent(QMouseEvent *e) override {
    cancel();
    auto hit = itemAt(e->position().toPoint());
    armed = e->button() == Qt::LeftButton && hit && canDrag && canDrag();
    origin = e->globalPosition().toPoint();
    picked.clear();
    if (armed && hit->isSelected() && !(e->modifiers() & Qt::ControlModifier)) {
      for (int i = 0; i < count(); ++i)
        if (item(i)->isSelected())
          picked << i;
    }
    QListWidget::mousePressEvent(e);
    if (armed && picked.isEmpty()) {
      for (int i = 0; i < count(); ++i)
        if (item(i)->isSelected())
          picked << i;
      if (picked.isEmpty())
        armed = false;
    }
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (!armed || !(e->buttons() & Qt::LeftButton))
      return QListWidget::mouseMoveEvent(e);
    auto p = e->globalPosition().toPoint();
    if (!dragging &&
        (p - origin).manhattanLength() < QApplication::startDragDistance())
      return;
    dragging = true;
    track(p);
  }
  void mouseReleaseEvent(QMouseEvent *e) override {
    bool drop = dragging && e->button() == Qt::LeftButton;
    cancel();
    if (!drop)
      return QListWidget::mouseReleaseEvent(e);
    if (picked.isEmpty() || picked.last() >= count())
      return;
    clearSelection();
    for (int r : picked)
      item(r)->setSelected(true);
    auto global = e->globalPosition().toPoint();
    auto slot = position(global, false);
    if (slot >= 0)
      reorderAt(slot);
    else if (target && target(global).first)
      send(global, e->modifiers().testFlag(Qt::ShiftModifier));
  }
  void keyPressEvent(QKeyEvent *event) override {
    if (event->key() == Qt::Key_Escape && armed) {
      cancel();
      return;
    }
    QListWidget::keyPressEvent(event);
  }
  void hideEvent(QHideEvent *event) override {
    cancel();
    QListWidget::hideEvent(event);
  }

public:
  std::function<bool()> canDrag;
  std::function<QPair<QWidget *, QRect>(QPoint)> target;
  std::function<void(QPoint, bool)> send;
  std::function<void(int)> reorderAt;
  SpriteList() {
    connect(&scroll, &QTimer::timeout, this, [this] {
      auto bar = verticalScrollBar();
      bar->setValue(bar->value() + direction * bar->singleStep());
      track(last);
    });
  }
  ~SpriteList() override { delete indicator.data(); }
  // The drop slot refers to the original list, before removing selected rows.
  static std::vector<size_t> order(int count, const QList<int> &rows,
                                   int slot) {
    if (rows.isEmpty() || slot < 0 || slot > count)
      return {};
    std::vector<bool> used(count);
    for (int row : rows) {
      if (row < 0 || row >= count || used[row])
        return {};
      used[row] = true;
    }
    std::vector<size_t> result;
    for (int i = 0; i <= count; ++i) {
      if (i == slot)
        result.insert(result.end(), rows.begin(), rows.end());
      if (i < count && !used[i])
        result.push_back(i);
    }
    return result;
  }
};
