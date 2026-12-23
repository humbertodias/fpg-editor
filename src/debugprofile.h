#pragma once
#include "language.h"
#include <QtWidgets>

namespace Bennu {
class ProfileChart final : public QWidget {
  QString title, unit;
  QColor color;
  QList<double> samples;

public:
  ProfileChart(QString label, QString suffix, QColor tint)
      : title(label), unit(suffix), color(tint) {
    setMinimumSize(122, 106);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(title);
    Language::onChange(this, [this] {
      title = loc(objectName());
      setAccessibleName(title);
      update();
    });
  }
  void clear() {
    samples.clear();
    setProperty("reading", QVariant{});
    update();
  }
  void add(double value) {
    if (samples.size() >= 120)
      samples.removeFirst();
    samples.append(value);
    setProperty("reading", value);
    update();
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#162234"));
    p.drawRoundedRect(rect(), 7, 7);
    p.setPen(QColor("#c5d5e7"));
    p.drawText(10, 19, title);
    auto font = p.font();
    font.setBold(true);
    font.setPixelSize(18);
    p.setFont(font);
    double current = samples.isEmpty() ? -1 : samples.last();
    QString text =
        current < 0 ? QString("—") : QString::number(current, 'f', 1) + unit;
    p.setPen(Qt::white);
    p.drawText(10, 43, text);
    if (current < 0)
      return;
    const double peak =
        qMax(1., *std::max_element(samples.cbegin(), samples.cend()));
    QRectF plot(9, 53, width() - 18, height() - 62);
    p.setPen(QColor("#344458"));
    for (int i = 0; i < 3; i++) {
      double y = plot.top() + plot.height() * i / 2;
      p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }
    QPainterPath path;
    bool gap = true;
    for (int i = 0; i < samples.size(); i++) {
      if (samples[i] < 0) {
        gap = true;
        continue;
      }
      QPointF point(plot.right() - (samples.size() - 1 - i) * plot.width() /
                                       qMax<qsizetype>(12, samples.size() - 1),
                    plot.bottom() - plot.height() * samples[i] / peak);
      if (gap)
        path.moveTo(point);
      else
        path.lineTo(point);
      gap = false;
    }
    p.setPen(QPen(color, 2));
    p.drawPath(path);
    p.setBrush(color);
    p.drawEllipse(path.currentPosition(), 2.5, 2.5);
  }
};

class DebugProfiler final : public QDialog {
  struct Cost {
    QString name, kind;
    quint64 runs = 0, total = 0, recent = 0, pending = 0;
    uint pid = 0;
  };
  QMap<QString, Cost> costs;
  QList<ProfileChart *> charts;
  QTreeWidget *table;
  QLabel *hotspot;
  QComboBox *order;
  QTimer refresh;
  quint64 elapsed = 0;
  bool dirty = false;
  void render() {
    if (!dirty || !isVisible())
      return;
    dirty = false;
    QList<Cost> sorted = costs.values();
    const bool recent = order->currentIndex() == 1;
    auto weight = [recent](const Cost &a) {
      return recent ? a.recent : a.total;
    };
    std::stable_sort(
        sorted.begin(), sorted.end(),
        [&](const Cost &a, const Cost &b) { return weight(a) > weight(b); });
    quint64 sum = 0;
    for (const auto &c : std::as_const(sorted))
      sum += weight(c);
    auto percent = [sum](quint64 n) {
      return QString::number(sum ? 100. * n / sum : 0, 'f', 1) + "%";
    };
    auto ms = [](double us) { return QString::number(us / 1000, 'f', 3); };
    QString top = loc("Waiting");
    table->setUpdatesEnabled(false);
    const auto selected = table->currentItem()
                              ? table->currentItem()->data(0, Qt::UserRole)
                              : QVariant();
    int row = 0;
    for (const auto &c : std::as_const(sorted)) {
      auto item = table->topLevelItem(row);
      if (!item)
        item = new QTreeWidgetItem(table);
      item->setData(0, Qt::UserRole, QString::number(c.pid) + "/" + c.kind + "/" + c.name);
      item->setData(0, Qt::UserRole + 1, c.pid ? QString::number(c.pid) : QString());
      item->setData(0, Qt::UserRole + 2, c.kind == "Other" ? QString() : c.name);
      if (selected.isValid() && selected == item->data(0, Qt::UserRole))
        table->setCurrentItem(item);
      const auto share = percent(weight(c));
      const auto label =
          (c.kind == "Other" ? loc(c.kind) : c.name) + (c.pid ? " #" + QString::number(c.pid) : QString());
      if (!row && sum)
        top = label + "  ·  " + share;
      QStringList columns{label,
                          loc(c.kind),
                          QString::number(c.runs),
                          ms(c.total),
                          c.runs ? ms(double(c.total) / c.runs) : QString("—"),
                          ms(c.recent),
                          share};
      for (int i = 0; i < columns.size(); i++) {
        item->setText(i, columns[i]);
        if (i >= 2)
          item->setTextAlignment(i, Qt::AlignRight | Qt::AlignVCenter);
        item->setBackground(i, !row && sum ? QBrush(QColor(240, 161, 38, 56))
                                           : QBrush());
      }
      ++row;
    }
    while (table->topLevelItemCount() > row)
      delete table->takeTopLevelItem(row);
    table->setUpdatesEnabled(true);
    hotspot->setText(loc("Highest self time") + "   " + top + "     ·     " +
                     QString::number(elapsed / 1e6, 'f', 2) + " s");
  }

public:
  explicit DebugProfiler(QWidget *parent) : QDialog(parent) {
    setWindowTitle(loc("Profiler"));
    setObjectName("Profiler");
    resize(860, 500);
    auto layout = new QVBoxLayout(this);
    auto plots = new QHBoxLayout;
    layout->addLayout(plots);
    auto chart = [&](QString key, QString suffix, const char *color) {
      auto view = new ProfileChart(loc(key), suffix, QColor(color));
      view->setObjectName(key);
      charts.append(view);
      plots->addWidget(view);
    };
#ifdef Q_OS_WASM
    chart("Frame time", " ms", "#64c9ff");
    chart("Wasm memory", " MiB", "#bfa5ff");
#else
    chart("CPU", "%", "#64c9ff");
    chart("Resident memory", " MiB", "#bfa5ff");
#endif
    chart("FPS", "", "#68e1ba");
    chart("VM activity", "%", "#ffbe62");
    auto bar = new QHBoxLayout;
    hotspot = new QLabel;
    hotspot->setTextFormat(Qt::PlainText);
    hotspot->setObjectName("Hotspot");
    hotspot->setMinimumWidth(0);
    hotspot->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    order = new QComboBox;
    order->setObjectName("Profile interval");
    order->addItems({loc("Whole run"), loc("Latest interval")});
    bar->addWidget(hotspot, 1);
    bar->addWidget(order);
    layout->addLayout(bar);
    table = new QTreeWidget;
    table->setObjectName("Profile costs");
    table->setRootIsDecorated(false);
    table->setAlternatingRowColors(true);
    auto captions = [this] {
      setWindowTitle(loc("Profiler"));
      order->setItemText(0, loc("Whole run"));
      order->setItemText(1, loc("Latest interval"));
      table->setHeaderLabels({loc("Routine"), loc("Kind"), loc("Runs"),
                            loc("Self (ms)"), loc("Mean (ms)"),
                            loc("Latest (ms)"), loc("Share")});
    };
    captions();
    Language::onChange(this, [this, captions] {
      captions();
      dirty = true;
      render();
    });
    table->header()->setStretchLastSection(false);
    table->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < 7; i++)
      table->setColumnWidth(i, 105);
    layout->addWidget(table);
    auto hint =
        Language::text(new QLabel, "Self time excludes nested calls and debugger pauses.");
    hint->setWordWrap(true);
    auto footer = new QHBoxLayout;
    footer->addWidget(hint, 1);
    auto links = new QToolButton;
    links->setObjectName("Profile links");
    footer->addWidget(links);
    for (auto key : {QString("Debug / Continue"), QString("Pause")}) {
      auto button =
          Language::text(new QPushButton, key, key == "Pause" ? " (F6)" : " (F5)");
      button->setAutoDefault(false);
      button->setObjectName(key);
      button->setShortcut(
          QKeySequence(key == "Pause" ? Qt::Key_F6 : Qt::Key_F5));
      footer->addWidget(button);
    }
    layout->addLayout(footer);
    connect(order, &QComboBox::currentIndexChanged, this, [this] {
      dirty = true;
      render();
    });
    connect(&refresh, &QTimer::timeout, this, [this] { render(); });
    refresh.setInterval(250);
    reset();
  }
  void refreshTable() { render(); }
  void showEvent(QShowEvent *e) override {
    QDialog::showEvent(e);
#ifdef Q_OS_WASM
    const auto available = screen()->availableGeometry();
    resize(qBound(550, available.width() * 64 / 100, 880),
           qMin(480, available.height() - 60));
    move(available.left() + 10, available.top() + 55);
    EM_ASM({
      document.documentElement.style.setProperty("--bennu-player-width",
                                                 "30vw");
    });
#endif
    refresh.start();
    render();
  }
  void hideEvent(QHideEvent *e) override {
#ifdef Q_OS_WASM
    EM_ASM({
      document.documentElement.style.removeProperty("--bennu-player-width");
    });
#endif
    refresh.stop();
    QDialog::hideEvent(e);
  }
  void reset() {
    costs.clear();
    elapsed = 0;
    for (auto chart : charts)
      chart->clear();
    dirty = true;
    render();
  }
  void read(const QStringList &fields) {
    if (fields[1] == "COST") {
      if (fields.size() != 7)
        return;
      auto key = fields[2] + "/" + fields[3] + "/" + fields[6];
      if (!costs.contains(key) && costs.size() >= 513)
        return;
      auto &c = costs[key];
      c.pid = fields[2].toUInt();
      c.kind = (fields[3] == "F"   ? "Function"
                   : fields[3] == "P" ? "Process"
                                      : "Other");
      c.name = fields[3] == "O" ? c.kind : fields[6];
      c.runs += fields[4].toULongLong();
      const auto us = fields[5].toULongLong();
      c.total += us;
      c.pending += us;
      return;
    }
    if (fields.size() != 6)
      return;
    const auto wall = fields[2].toULongLong();
    const auto cpu = fields[3].toLongLong();
    const auto bytes = fields[4].toULongLong();
    quint64 vm = 0;
    for (auto &c : costs) {
      c.recent = std::exchange(c.pending, quint64(0));
      vm += c.recent;
    }
    elapsed += wall;
#ifdef Q_OS_WASM
    Q_UNUSED(cpu);
    auto frames = fields[5].toUInt();
    charts[0]->add(frames ? wall / 1000. / frames : -1);
#else
    charts[0]->add(cpu < 0 || !wall ? -1 : 100. * cpu / wall);
#endif
    charts[1]->add(bytes ? bytes / 1048576. : -1);
    charts[2]->add(wall ? 1e6 * fields[5].toUInt() / wall : 0);
    charts[3]->add(wall ? qMin(100., 100. * vm / wall) : 0);
    dirty = true;
  }
};
} // namespace Bennu
