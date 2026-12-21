#pragma once
#include "language.h"
#include <QtWidgets>
#ifndef Q_OS_WASM
#include "playerbuffer.h"
#endif

class GameView final : public QWidget {
  QTimer timer;
#ifndef Q_OS_WASM
  // Replay runs alongside the paused VM. Promote its mapping only after
  // snapshot verification, without truncating either player's live file.
  struct Mapping {
    QFile file;
    PlayerBuffer *data = nullptr;
  };
  std::unique_ptr<Mapping> live, pending;
  PlayerBuffer *buffer = nullptr;
  QImage frame;
  QRect bounds() const {
    auto size = frame.size().scaled(this->size(), Qt::KeepAspectRatio);
    return QRect(
        QPoint((width() - size.width()) / 2, (height() - size.height()) / 2),
        size);
  }
  void refresh() {
    if (!buffer)
      return;
    auto &ready = *reinterpret_cast<QAtomicInt *>(&buffer->ready);
    int state = ready.loadAcquire();
    if (state < 0) {
      closeBuffer();
      return;
    }
    if (state != 1)
      return;
    int w = buffer->width, h = buffer->height;
    if (w > 0 && h > 0 && w <= PLAYER_PIXELS / h && w <= 16384 && h <= 16384)
      frame = QImage(reinterpret_cast<uchar *>(buffer->pixels), w, h,
                     QImage::Format_RGB32)
                  .copy();
    ready.storeRelease(0);
    update();
  }
  void key(QKeyEvent *e, bool down) {
    if (!buffer) {
      e->ignore();
      return;
    }
    if (e->isAutoRepeat())
      return;
    int k = e->key();
    static const QHash<int, int> codes{
        {Qt::Key_0, 39},      {Qt::Key_Return, 40},    {Qt::Key_Enter, 40},
        {Qt::Key_Escape, 41}, {Qt::Key_Backspace, 42}, {Qt::Key_Tab, 43},
        {Qt::Key_Space, 44},  {Qt::Key_Minus, 45},     {Qt::Key_Equal, 46},
        {Qt::Key_Comma, 54},  {Qt::Key_Period, 55},    {Qt::Key_Slash, 56},
        {Qt::Key_Insert, 73}, {Qt::Key_Home, 74},      {Qt::Key_PageUp, 75},
        {Qt::Key_Delete, 76}, {Qt::Key_End, 77},       {Qt::Key_PageDown, 78},
        {Qt::Key_Right, 79},  {Qt::Key_Left, 80},      {Qt::Key_Down, 81},
        {Qt::Key_Up, 82},     {Qt::Key_Control, 224},  {Qt::Key_Shift, 225},
        {Qt::Key_Alt, 226}};
    int scan = k >= Qt::Key_A && k <= Qt::Key_Z      ? k - Qt::Key_A + 4
               : k >= Qt::Key_1 && k <= Qt::Key_9    ? k - Qt::Key_1 + 30
               : k >= Qt::Key_F1 && k <= Qt::Key_F12 ? k - Qt::Key_F1 + 58
                                                     : codes.value(k);
    if (scan)
      buffer->keys[scan] = down;
  }
  void keyPressEvent(QKeyEvent *e) override { key(e, true); }
  void keyReleaseEvent(QKeyEvent *e) override { key(e, false); }
  void focusOutEvent(QFocusEvent *e) override {
    if (buffer) {
      memset(buffer->keys, 0, sizeof buffer->keys);
      buffer->buttons = 0;
    }
    QWidget::focusOutEvent(e);
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (!buffer || frame.isNull())
      return;
    auto r = bounds();
    if (r.isEmpty())
      return;
    auto p = e->position().toPoint() - r.topLeft();
    buffer->x = qBound(0, p.x() * frame.width() / r.width(), frame.width() - 1);
    buffer->y =
        qBound(0, p.y() * frame.height() / r.height(), frame.height() - 1);
    buffer->buttons = (e->buttons() & Qt::LeftButton ? 1 : 0) |
                      (e->buttons() & Qt::MiddleButton ? 2 : 0) |
                      (e->buttons() & Qt::RightButton ? 4 : 0);
  }
  void mousePressEvent(QMouseEvent *e) override { mouseMoveEvent(e); }
  void mouseReleaseEvent(QMouseEvent *e) override { mouseMoveEvent(e); }
#else
  void refresh() {
    auto p = mapToGlobal(QPoint());
    bool visible = isVisible() &&
                   (!QApplication::activeModalWidget() ||
                    QApplication::activeModalWidget() == window()) &&
                   !QApplication::activePopupWidget() &&
                   QApplication::activeWindow() == window();
    // clang-format off
    EM_ASM({
      const f=document.querySelector('iframe[title="BennuGD"]');
      if(!f)return;
      const r=document.getElementById('screen').getBoundingClientRect();
      f.style.left=(r.left+$0)+'px';
      f.style.top=(r.top+$1)+'px';
      f.style.width=$2+'px';
      f.style.height=$3+'px';
      f.style.boxSizing='border-box';
      f.style.opacity=$4?'1':'0';
      f.style.pointerEvents=$4?'auto':'none';
    },p.x(),p.y(),width(),height(),int(visible));
    // clang-format on
  }
#endif
  void paintEvent(QPaintEvent *) override {
    QPainter painter(this);
    painter.fillRect(rect(), QColor("#090d16"));
#ifndef Q_OS_WASM
    if (!frame.isNull()) {
      painter.drawImage(bounds(), frame);
      return;
    }
#endif
    painter.setPen(QColor("#91a6ca"));
    painter.drawText(rect(), Qt::AlignCenter, loc("Run") + "   ·   F9");
  }

public:
  GameView() {
    setObjectName("Game preview");
    setMinimumSize(150, 96);
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
    connect(&timer, &QTimer::timeout, this, &GameView::refresh);
#ifdef Q_OS_WASM
    timer.start(60);
#endif
  }
#ifndef Q_OS_WASM
  ~GameView() override { closeBuffer(); }
  void closeBuffer() {
    timer.stop();
    buffer = nullptr;
    live.reset();
    pending.reset();
    frame = {};
    update();
  }
  bool prepare(const QString &path, QProcessEnvironment &env) {
    auto mapping = std::make_unique<Mapping>();
    auto &file = mapping->file;
    file.setFileName(path);
    if (!file.open(QIODevice::ReadWrite | QIODevice::NewOnly) ||
        !file.resize(sizeof(PlayerBuffer)))
      return false;
    auto data =
        reinterpret_cast<PlayerBuffer *>(file.map(0, sizeof(PlayerBuffer)));
    if (!data)
      return false;
    static_assert(sizeof(QAtomicInt) == sizeof(int32_t));
    new (&data->ready) QAtomicInt(0);
    mapping->data = data;
    pending = std::move(mapping);
    env.insert("FPG_PLAYER_FILE", path);
    // The host owns the only visible window. Keep SDL audio independent.
    env.insert("SDL_VIDEO_DRIVER", "dummy");
    env.insert("SDL_VIDEODRIVER", "dummy");
    return true;
  }
  void activate(bool focus) {
    live = std::move(pending);
    buffer = live->data;
    timer.start(16);
    if (focus)
      setFocus();
  }
  void discardPending() { pending.reset(); }
#endif
};
