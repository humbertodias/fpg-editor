#include "prgeditor.h"
#include "assetbytes.h"
#include "language.h"
#include "projectasset.h"
#include <QtTest>
#include <iostream>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed " << #x << "\n";                       \
      return 1;                                                                \
    }                                                                          \
  } while (false)
int main(int argc, char **argv) {
  QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  QApplication app(argc, argv);
  QTemporaryDir dir;
  CHECK(dir.isValid());
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
  const auto tools = qEnvironmentVariable("TEST_BENNU_DIR");
  if (!tools.isEmpty()) {
    qputenv("PATH", tools.toLocal8Bit() + QDir::listSeparator().toLatin1() +
                        qgetenv("PATH"));
    // A preview run must explicitly select its own headless video driver.
    qputenv("SDL_VIDEO_DRIVER", "invalid-host-driver");
    qputenv("SDL_AUDIO_DRIVER", "dummy");
  }
  QStringList assets = {"demo32.fpg", "demo32.map", "letters.fnt",
                        "letters32.fnx"};
  for (auto name : assets)
    CHECK(QFile::copy("samples/" + name, dir.filePath(name)));
  CHECK(QFile::copy("samples/catch.prg", dir.filePath("main.prg")));
  QFile file(dir.filePath("main.prg"));
  CHECK(file.open(QIODevice::ReadOnly));
  Language::init();
  Language::apply(0);
  auto window = openIde();
  auto bar = window->findChild<QMenuBar *>("mainMenus");
  CHECK(bar && bar->actions().size() == 6);
  CHECK(bar->isNativeMenuBar() == (app.platformName() == "cocoa"));
  if (bar->isNativeMenuBar()) {
    CHECK(!bar->isVisible());
  } else {
    CHECK(QTest::qWaitFor([&] {
      return bar->isVisible() && bar->height() > 0 &&
             !bar->actionGeometry(bar->actions().value(0)).isEmpty();
    }, 1500));
    auto firstMenu = bar->actions().first()->menu();
    CHECK(firstMenu);
    QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier,
                      bar->actionGeometry(bar->actions().first()).center());
    CHECK(QTest::qWaitFor([&] { return firstMenu->isVisible(); }));
    firstMenu->close();
  }
  auto source = window->findChild<QTabWidget *>("documents");
  auto draft = dynamic_cast<PrgPage *>(source->currentWidget());
  CHECK(draft);
  draft->insertPlainText("File Project Code");
  auto cursor = draft->textCursor();
  cursor.setPosition(4);
  draft->setTextCursor(cursor);
  for (int i = 0; i < Language::names.size(); ++i) {
    Language::apply(i);
    CHECK(source->currentWidget() == draft && draft->document()->isModified());
    CHECK(draft->toPlainText() == "File Project Code" && draft->textCursor().position() == 4);
    auto menus = window->findChild<QMenuBar *>("mainMenus");
    CHECK(menus && menus->actions().size() == 6);
    int position = 0;
    for (QString title : {"File", "Edit", "Code", "Project", "Debug", "Language"}) {
      CHECK(Language::table.contains(title));
      CHECK(menus->actions().at(position++)->text() == loc(title));
    }
    auto fileMenu = menus->findChild<QMenu *>("File");
    auto editMenu = menus->findChild<QMenu *>("Edit");
    auto languages = menus->findChild<QMenu *>("Language");
    CHECK(fileMenu && editMenu && languages);
    CHECK(fileMenu->actions().first()->text() == loc("Open files…"));
    CHECK(fileMenu->actions().first()->shortcut() == QKeySequence::Open);
    auto find = editMenu->findChild<QAction *>("Find");
    CHECK(find && find->text() == loc("Find") && find->shortcut() == QKeySequence::Find);
    find->trigger();
    CHECK(window->findChild<QWidget *>("sourceSearch")->isVisible());
    CHECK(languages->actions().size() == Language::names.size());
    CHECK(languages->actions().at(i)->isChecked());
    auto search = window->findChild<QWidget *>("sourceSearch");
    CHECK(search->findChild<QLineEdit *>()->placeholderText() == loc("Find"));
    auto runButton = window->findChild<QPushButton *>("Run");
    CHECK(runButton && runButton->text() == loc("Run") && runButton->shortcut() == QKeySequence(Qt::Key_F9));
    CHECK(window->findChild<QDialog *>("Profiler")->windowTitle() == loc("Profiler"));
    CHECK(window->findChild<QDialog *>("Visual debugger")->windowTitle() == loc("Visual debugger"));
    CHECK(window->findChild<QTreeWidget *>("Variables")->headerItem()->text(0) == loc("Variables"));
  }
  draft->undo();
  CHECK(draft->toPlainText().isEmpty());
  QTest::keyClick(window, Qt::Key_Escape);
  draft->document()->setModified(false);
  window->close();
  QTest::qWait(40);
  Language::apply(0);
  QTemporaryDir parent;
  CHECK(parent.isValid());
  auto maker = openIde();
  auto action = maker->findChild<QAction *>("newProject");
  CHECK(action);
  action->trigger();
  auto name = maker->findChild<QLineEdit *>("projectNameInput");
  auto location = maker->findChild<QLineEdit *>("projectParent");
  CHECK(name && location);
  location->setText(parent.path());
  name->setText("../invalid");
  QTest::keyClick(name, Qt::Key_Return);
  CHECK(name->isVisible());
  name->setText("My Game");
  QTest::keyClick(name, Qt::Key_Return);
  QTest::qWait(50);
  QDir gameDir(parent.filePath("My Game"));
  CHECK(gameDir.exists("code") && gameDir.exists("assets"));
  QFile entry(gameDir.filePath("main.prg"));
  CHECK(entry.open(QIODevice::ReadWrite));
  CHECK(entry.readAll().contains("Hello from div-ide!"));
  CHECK(entry.write("include \"code/helper.inc\"\n// keep") > 0);
  entry.close();
  auto createdTree = maker->findChild<QTreeWidget *>("projectFiles");
  auto docs = maker->findChild<QTabWidget *>("documents");
  CHECK(createdTree && docs && docs->tabText(docs->currentIndex()) == "main.prg");
  CHECK(createdTree->topLevelItem(0)->childCount() == 2);
  CHECK(createdTree->topLevelItem(1)->childCount() == 1);
  auto folderAction = [&](QString path, int index) {
    for (QTreeWidgetItemIterator it(createdTree); *it; ++it) {
      if ((*it)->data(0, Qt::UserRole).toString() != path)
        continue;
      createdTree->customContextMenuRequested(createdTree->visualItemRect(*it).center());
      auto popup = qobject_cast<QMenu *>(app.activePopupWidget());
      if (!popup || popup->actions().size() <= index)
        return false;
      popup->actions()[index]->trigger();
      popup->close();
      return true;
    }
    return false;
  };
  // Reopen main after the external edit, and leave a second source closed.
  docs->tabCloseRequested(0);
  QTest::qWait(50);
  auto mainItem = createdTree->findItems("main.prg", Qt::MatchRecursive).value(0);
  CHECK(mainItem);
  createdTree->setCurrentItem(mainItem);
  createdTree->itemActivated(mainItem, 0);
  QTest::qWait(50);
  auto mainPage = dynamic_cast<PrgPage *>(docs->currentWidget());
  CHECK(mainPage && mainPage->toPlainText().contains("code/helper.inc"));
  CHECK(folderAction("code/", 0));
  auto closed = maker->findChild<QInputDialog *>();
  CHECK(closed);
  closed->setTextValue("refs.inc");
  closed->accept();
  QTest::qWait(50);
  docs->tabCloseRequested(docs->currentIndex());
  QTest::qWait(50);
  auto read = [&](QString path) {
    QFile f(gameDir.filePath(path));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
  };
  QFile refs(gameDir.filePath("code/refs.inc"));
  CHECK(refs.open(QIODevice::WriteOnly));
  CHECK(refs.write("\xef\xbb\xbfinclude \"helper.inc\"\r\n"
                   "load_map('assets/demo32.map');\n"
                   "// load_map('assets/demo32.map');\r\n") > 0);
  refs.close();
  CHECK(folderAction("code/", 0));
  auto filename = maker->findChild<QInputDialog *>();
  CHECK(filename);
  filename->setTextValue("helper.inc");
  filename->accept();
  QTest::qWait(50);
  CHECK(gameDir.exists("code/helper.inc"));
  CHECK(docs->tabText(docs->currentIndex()) == "helper.inc");
  CHECK(folderAction("assets/", 1));
  auto picker = maker->findChild<QFileDialog *>();
  CHECK(picker && picker->fileMode() == QFileDialog::ExistingFiles);
  picker->setDirectory(dir.path());
  QTest::qWait(100);
  auto edit = picker->findChild<QLineEdit *>("fileNameEdit");
  CHECK(edit);
  edit->setText(R"("demo32.map" "demo32.fpg")");
  CHECK(picker->selectedFiles().size() == 2);
  static_cast<QDialog *>(picker)->accept();
  QTest::qWait(50);
  QFile imported(gameDir.filePath("assets/demo32.map"));
  QFile original(dir.filePath("demo32.map"));
  CHECK(imported.open(QIODevice::ReadOnly) && original.open(QIODevice::ReadOnly));
  CHECK(gameDir.exists("assets/demo32.fpg"));
  CHECK(imported.readAll() == original.readAll());
  CHECK(folderAction("assets/", 0));
  auto duplicate = maker->findChild<QInputDialog *>();
  CHECK(duplicate);
  duplicate->setTextValue("demo32.map");
  duplicate->accept();
  QTest::qWait(50);
  auto warning = maker->findChild<QMessageBox *>();
  CHECK(warning);
  warning->accept();
  CHECK(imported.seek(0) && original.seek(0));
  CHECK(imported.readAll() == original.readAll());
  CHECK(createdTree->findItems("demo32.map", Qt::MatchRecursive).size() == 1);
  QTest::qWait(50);
  auto changePath = [&](QString path, int actionIndex, QString value) {
    if (!folderAction(path, actionIndex))
      return false;
    auto input = qobject_cast<QInputDialog *>(app.activeModalWidget());
    if (!input)
      return false;
    if (!input->comboBoxItems().isEmpty() && !input->comboBoxItems().contains(value))
      return false;
    input->setTextValue(value);
    input->accept();
    QTest::qWait(30);
    return true;
  };
  auto confirmDelete = [&](QString path, bool accept) {
    if (!folderAction(path, path.endsWith('/') ? 5 : 2))
      return false;
    auto box = qobject_cast<QMessageBox *>(app.activeModalWidget());
    if (!box || !box->button(QMessageBox::Yes))
      return false;
    box->button(accept ? QMessageBox::Yes : QMessageBox::Cancel)->click();
    QTest::qWait(30);
    return true;
  };
  auto helper = dynamic_cast<PrgPage *>(docs->currentWidget());
  CHECK(helper);
  helper->insertPlainText("image = \"assets/demo32.map\"; // unsaved");
  imported.close();
  CHECK(changePath("assets/demo32.map", 0, "hero.map"));
  CHECK(helper->toPlainText() == "image = \"assets/hero.map\"; // unsaved");
  CHECK(read("code/helper.inc").isEmpty());
  CHECK(read("code/refs.inc") == "\xef\xbb\xbfinclude \"helper.inc\"\r\n"
                                 "load_map('assets/hero.map');\n"
                                 "// load_map('assets/demo32.map');\r\n");
  helper->undo();
  CHECK(helper->toPlainText().contains("assets/demo32.map"));
  helper->redo();
  // One incompatible closed file prevents partial changes to other sources.
  const auto originalMain = read("main.prg");
  const auto utf8Refs = read("code/refs.inc");
  CHECK(refs.open(QIODevice::WriteOnly));
  CHECK(refs.write("// \x82\r\ninclude \"helper.inc\"\r\n") > 0);
  refs.close();
  CHECK(changePath("code/helper.inc", 0, QString::fromUtf8("\xe6\xbc\xa2.inc")));
  auto encodingWarning = qobject_cast<QMessageBox *>(app.activeModalWidget());
  CHECK(encodingWarning);
  encodingWarning->accept();
  QTest::qWait(30);
  CHECK(gameDir.exists("code/helper.inc") && read("main.prg") == originalMain);
  CHECK(mainPage->toPlainText().contains("code/helper.inc"));
  CHECK(refs.open(QIODevice::WriteOnly));
  CHECK(refs.write(utf8Refs) == utf8Refs.size());
  refs.close();
  CHECK(changePath("code/helper.inc", 0, "tools.inc"));
  CHECK(gameDir.exists("code/tools.inc") && !gameDir.exists("code/helper.inc"));
  CHECK(read("code/refs.inc").contains("include \"tools.inc\""));
  CHECK(mainPage->toPlainText().contains("code/tools.inc"));
  CHECK(!mainPage->document()->isModified());
  CHECK(changePath("code/", 3, "lib"));
  CHECK(read("main.prg").contains("lib/tools.inc"));
  CHECK(changePath("lib/", 4, "/assets/"));
  CHECK(helper->path == gameDir.filePath("assets/lib/tools.inc"));
  CHECK(helper->document()->isModified() && helper->toPlainText().endsWith("// unsaved"));
  CHECK(read("main.prg").contains("assets/lib/tools.inc"));
  CHECK(mainPage->toPlainText().contains("assets/lib/tools.inc"));
  CHECK(changePath("assets/lib/tools.inc", 1, "/"));
  CHECK(gameDir.exists("tools.inc") && helper->path == gameDir.filePath("tools.inc"));
  CHECK(read("main.prg").contains("include \"tools.inc\""));
  CHECK(read("assets/lib/refs.inc").contains("include \"../../tools.inc\""));
  CHECK(confirmDelete("tools.inc", false));
  CHECK(gameDir.exists("tools.inc"));
  CHECK(confirmDelete("tools.inc", true));
  CHECK(!gameDir.exists("tools.inc") && docs->count() == 1);
  CHECK(changePath("main.prg", 1, "/assets/lib/"));
  CHECK(folderAction("assets/", 5));
  auto protectedMain = qobject_cast<QMessageBox *>(app.activeModalWidget());
  CHECK(protectedMain && !protectedMain->button(QMessageBox::Yes));
  protectedMain->accept();
  QTest::qWait(30);
  CHECK(changePath("assets/lib/main.prg", 1, "/"));
  CHECK(confirmDelete("assets/", true));
  CHECK(!gameDir.exists("assets") && gameDir.exists("main.prg"));
  action->trigger();
  name = maker->findChild<QLineEdit *>("projectNameInput");
  CHECK(name);
  maker->findChild<QLineEdit *>("projectParent")->setText(parent.path());
  name->setText("My Game");
  QTest::keyClick(name, Qt::Key_Return);
  CHECK(name->isVisible() && entry.open(QIODevice::ReadOnly));
  CHECK(entry.readAll().endsWith("// keep"));
  QTest::keyClick(name, Qt::Key_Escape);
  maker->close();
  QTest::qWait(30);
  auto single = openIde({file.fileName()});
  QTest::qWait(100);
  auto singleTree = single->findChild<QTreeWidget *>("projectFiles");
  auto singleTabs = single->findChild<QTabWidget *>("documents");
  CHECK(singleTabs && singleTabs->count() == 1 && singleTree);
  CHECK(singleTree->topLevelItem(0)->childCount() == 1);
  CHECK(singleTree->topLevelItem(1)->childCount() == 0);
  singleTabs->tabCloseRequested(0);
  QTest::qWait(50);
  CHECK(singleTabs->count() == 0);
  single->close();
  QTest::qWait(30);
  auto selected =
      openIde({dir.filePath("demo32.fpg"), dir.filePath("letters.fnt")});
  QTest::qWait(100);
  auto selectedTree = selected->findChild<QTreeWidget *>("projectFiles");
  auto selectedTabs = selected->findChild<QTabWidget *>("documents");
  CHECK(selectedTabs && selectedTabs->count() == 2 && selectedTree);
  CHECK(selectedTree->topLevelItem(0)->childCount() == 0);
  CHECK(selectedTree->topLevelItem(1)->childCount() == 2);
  selectedTabs->tabCloseRequested(1);
  selectedTabs->tabCloseRequested(0);
  QTest::qWait(50);
  CHECK(selectedTabs->count() == 0);
  selected->close();
  QTest::qWait(30);
  // A compressed FPG tab says so, and "Save without gzip" rewrites it plain.
  {
    QFile raw(dir.filePath("demo32.fpg"));
    CHECK(raw.open(QIODevice::ReadOnly));
    const auto plain = raw.readAll();
    const auto packed = AssetBytes::encode(Bytes(plain.begin(), plain.end()), true);
    QFile out(dir.filePath("packed.fpg"));
    CHECK(out.open(QIODevice::WriteOnly) && out.write(packed) == packed.size());
    out.close();
    auto ide = openIde({out.fileName(), dir.filePath("demo32.fpg")});
    QTest::qWait(100);
    auto tabs = ide->findChild<QTabWidget *>("documents");
    CHECK(tabs && tabs->count() == 2);
    auto tagOf = [&](int i) {
      for (auto side : {QTabBar::LeftSide, QTabBar::RightSide})
        if (auto tag = qobject_cast<QLabel *>(tabs->tabBar()->tabButton(i, side));
            tag && tag->objectName() == "compressionTag")
          return tag->text();
      return QString();
    };
    CHECK(tagOf(0) == "gzip" && tagOf(1) == "no gzip");
    QAction *strip = nullptr;
    for (auto action : tabs->widget(0)->findChildren<QAction *>())
      if (action->text() == "Save without gzip")
        strip = action;
    CHECK(strip && strip->isEnabled());
    strip->trigger();
    QTest::qWait(30);
    CHECK(out.open(QIODevice::ReadOnly) && out.readAll() == plain);
    out.close();
    CHECK(tagOf(0) == "no gzip");
    ide->close();
    QTest::qWait(30);
  }
  // Tab context menu: one confirmation lists every unsaved tab it closes.
  auto several = openIde({file.fileName(), dir.filePath("demo32.fpg"),
                          dir.filePath("letters.fnt")});
  QTest::qWait(100);
  auto severalTabs = several->findChild<QTabWidget *>("documents");
  CHECK(severalTabs && severalTabs->count() == 3);
  auto edited = dynamic_cast<PrgPage *>(severalTabs->widget(0));
  CHECK(edited);
  edited->insertPlainText("// unsaved\n");
  auto tabCommand = [&](int tab, QString name) {
    auto bar = severalTabs->tabBar();
    bar->customContextMenuRequested(bar->tabRect(tab).center());
    auto popup = qobject_cast<QMenu *>(app.activePopupWidget());
    auto item = popup ? popup->findChild<QAction *>(name) : nullptr;
    if (!item || !item->isEnabled())
      return false;
    item->trigger();
    popup->close();
    QTest::qWait(30);
    return true;
  };
  auto answer = [&](bool accept) {
    auto box = qobject_cast<QMessageBox *>(app.activeModalWidget());
    if (!box || !box->text().contains("main.prg"))
      return false;
    box->button(accept ? QMessageBox::Yes : QMessageBox::Cancel)->click();
    QTest::qWait(30);
    return true;
  };
  CHECK(tabCommand(2, "closeOtherTabs") && answer(false));
  CHECK(severalTabs->count() == 3);
  CHECK(tabCommand(1, "closeTabsRight") && severalTabs->count() == 2);
  CHECK(!tabCommand(1, "closeTabsRight"));
  CHECK(tabCommand(0, "closeSavedTabs") && severalTabs->count() == 1);
  CHECK(severalTabs->widget(0) == edited);
  auto closeAllTabs = several->findChild<QAction *>("Close all tabs");
  CHECK(closeAllTabs && closeAllTabs->isEnabled());
  closeAllTabs->trigger();
  CHECK(answer(true) && severalTabs->count() == 0);
  several->close();
  QTest::qWait(30);
  auto ide = openIde();
  auto open = ide->findChild<QMenu *>("File");
  CHECK(open);
  auto folder = open->findChild<QAction *>("openProjectFolder");
  CHECK(folder);
  folder->trigger();
  auto chooser = ide->findChild<QFileDialog *>();
  CHECK(chooser && chooser->fileMode() == QFileDialog::Directory);
  chooser->setDirectory(dir.path());
  QTest::qWait(60);
  static_cast<QDialog *>(chooser)->accept();
  // The offscreen platform has no window manager to reactivate the parent.
  ide->activateWindow();
  CHECK(QTest::qWaitForWindowActive(ide));
  QTest::qWait(120);
  CHECK(ide && ide->windowTitle() == "div-ide");
  CHECK(!app.activeModalWidget() && ide->isVisible() && ide->isWindow());
  auto tree = ide->findChild<QTreeWidget *>("projectFiles");
  auto tabs = ide->findChild<QTabWidget *>("documents");
  CHECK(tree && tabs && tree->topLevelItemCount() == 2 && tabs->count() == 1);
  for (auto name : assets + assets) {
    auto items = tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive);
    CHECK(items.size() == 1);
    auto item = items.front();
    tree->scrollToItem(item);
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, {},
                      tree->visualItemRect(item).center());
    QTest::qWait(40);
    auto asset = dynamic_cast<AssetTab *>(tabs->currentWidget());
    CHECK(asset && asset->path == dir.filePath(name) && asset->widget());
  }
  CHECK(tabs->count() == 5);
  auto activeTab = tabs->currentWidget();
  auto hasButton = [](QWidget *w, QString label) {
    for (auto b : w->findChildren<QPushButton *>())
      if (b->text() == label)
        return true;
    return false;
  };
  tree->topLevelItem(0)->setExpanded(false);
  for (int lang : {1, 4, 0}) {
    Language::apply(lang);
    CHECK(tree->topLevelItem(0)->text(0) == loc("Code").toUpper());
    CHECK(!tree->topLevelItem(0)->isExpanded());
    CHECK(tree->topLevelItem(1)->text(0) == loc("Assets").toUpper());
    CHECK(tabs->count() == 5 && tabs->currentWidget() == activeTab);
    CHECK(hasButton(tabs->widget(1), loc("Animate")));
    CHECK(hasButton(tabs->widget(2), loc("Undo")));
    CHECK(hasButton(tabs->widget(3), loc("Export font")));
    CHECK(hasButton(tabs->widget(4), loc("Edit pixels")));
    for (int i = 1; i < tabs->count(); ++i) {
      auto asset = dynamic_cast<AssetTab *>(tabs->widget(i));
      CHECK(asset && !asset->dirty && asset->path == dir.filePath(assets[i-1]));
    }
  }
  tree->topLevelItem(0)->setExpanded(true);
  auto game = ide->findChild<QWidget *>("Game preview");
  auto console = ide->findChild<QPlainTextEdit *>("console");
  CHECK(game && game->isVisible() && console && console->isVisible());
  auto maximize = ide->findChild<QToolButton *>("maximizePreview");
  CHECK(maximize);
  auto normal = game->size();
  maximize->click();
  CHECK(QTest::qWaitFor([&] { return game->width() > normal.width(); }));
  CHECK(!console->isVisible() && !tabs->isVisible());
  maximize->click();
  CHECK(QTest::qWaitFor([&] { return game->size() == normal; }));
  CHECK(console->isVisible() && tabs->isVisible());
  if (!tools.isEmpty()) {
    auto run = ide->findChild<QPushButton *>("Run");
    CHECK(run);
    for (bool debug : {false, true}) {
      if (debug) {
        tabs->setCurrentIndex(0);
        auto inspector = ide->findChild<QSplitter *>("Debug panes");
        CHECK(inspector);
        QTest::keyClick(ide, Qt::Key_F5);
        CHECK(QTest::qWaitFor([&] { return inspector->isVisible(); }, 10000));
        QTest::keyClick(ide, Qt::Key_F5);
      } else
        run->click();
      bool frame = false;
      for (int i = 0; i < 500 && !frame; i++) {
        QTest::qWait(20);
        auto img = game->grab().toImage();
        for (int x = 0; x < img.width(); x += 2)
          for (int y = 0; y < img.height(); y += 2) {
            auto c = img.pixelColor(x, y);
            if (c.green() > 180 && c.red() < 120 && c.blue() > 120)
              frame = true;
          }
      }
      if (!frame)
        std::cerr << console->toPlainText().toStdString();
      CHECK(frame);
      auto player = ide->findChild<QProcess *>();
      CHECK(player &&
            player->processEnvironment().value("SDL_VIDEO_DRIVER") == "dummy");
      CHECK(player->processEnvironment().contains("FPG_PLAYER_FILE"));
      CHECK(QFileInfo(player->program()).baseName() == (debug ? "bgdi-dap" : "bgdi-debug"));
      CHECK(player->arguments().contains("--embedded") == !debug);
      CHECK(!player->arguments().contains("--debug"));
      if (debug) {
        auto stop = ide->findChild<QPushButton *>("Stop");
        CHECK(stop && stop->isEnabled());
        stop->click();
        CHECK(QTest::qWaitFor(
            [&] { return player->state() == QProcess::NotRunning; }));
        continue;
      }
      QTest::keyPress(game, Qt::Key_Escape);
      for (int i = 0; i < 200 && !run->isEnabled(); ++i)
        QTest::qWait(20);
      CHECK(run->isEnabled() &&
            console->toPlainText().contains("Exit code: 0"));
      auto last = game->grab().toImage();
      bool paddle = false;
      for (int y = 0; y < last.height(); ++y)
        for (int x = 0; x < last.width(); ++x) {
          auto c = last.pixelColor(x, y);
          paddle |= c.green() > 180 && c.red() < 120 && c.blue() > 120;
        }
      CHECK(paddle);
      maximize->click();
      CHECK(QTest::qWaitFor([&] { return game->width() > last.width() / last.devicePixelRatio(); }));
      maximize->click();
      CHECK(QTest::qWaitFor([&] { return game->grab().toImage() == last; }));
    }
  }
  auto create = ide->findChild<QMenu *>("newDocument");
  CHECK(create);
  for (auto action : create->actions().mid(0, 6)) {
    action->trigger();
    QApplication::processEvents();
    auto ext = action->text().toLower();
    CHECK(tabs->tabText(tabs->currentIndex()).contains("." + ext));
    if (auto a = dynamic_cast<AssetTab *>(tabs->currentWidget())) {
      CHECK(a->loose && a->dirty && !a->serialize().isEmpty());
      a->dirty = false;
    }
  }
  CHECK(tabs->count() == 11);
  ide->close();
  QTest::qWait(20);
}
