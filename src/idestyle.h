#pragma once
static constexpr auto ideStyle = R"(
QDialog#ide {background:#101520;color:#dbe5f6}
#ide QMenuBar#mainMenus {background:#151c2b;color:#dbe5f6;border-bottom:1px solid #28334a;padding:2px;spacing:3px}
#ide QMenuBar#mainMenus::item {padding:9px 13px;border-radius:4px;background:transparent}
#ide QMenuBar#mainMenus::item:selected {background:#293e61;color:white}
#ide QMenuBar#mainMenus::item:pressed {background:#375d9e}
#ide QMenuBar#mainMenus QMenu {background:#192235;color:#e0e9fa;border:1px solid #384a66;padding:4px}
#ide QMenuBar#mainMenus QMenu::item {padding:5px 28px;border-radius:3px}
#ide QMenuBar#mainMenus QMenu::item:selected {background:#365884;color:white}
#ide QMenuBar#mainMenus QMenu::item:disabled {color:#8494af}
#ide QMenuBar#mainMenus QMenu::separator {height:1px;background:#34425a;margin:4px 7px}
#ide #sourceSearch QCheckBox {color:#d8e3f5}
#ide #sourceSearch QLineEdit {background:#121927;color:#e0e9fa;border:1px solid #384a66;
 border-radius:3px;padding:4px 7px;selection-background-color:#365884}
#ide #sourceSearch QLineEdit:focus {border-color:#628fff}
#ide QToolBar {background:#151c2b;border:none;spacing:3px;padding:3px}
#ide QToolBar QToolButton, #ide QPushButton, #ide QToolButton, #ide QComboBox {
 background:#20293b;color:#d8e3f5;border:1px solid #303d54;border-radius:4px;padding:5px 8px}
#ide QToolButton:hover, #ide QPushButton:hover {background:#304364}
#ide QPushButton:disabled, #ide QToolButton:disabled {color:#79859b}
#ide QPushButton#Run:enabled {background:#486fe6;color:white;border-color:#608afa;font-weight:bold}
#ide > QLabel, #ide QWidget#projectBar QLabel {color:#b5c6df}
#ide QWidget#assetBody, #ide QScrollArea#projectAsset, #ide #assetBody QGroupBox,
#ide #assetBody QMenuBar, #ide #assetBody QCheckBox, #ide #assetBody QLabel {
 background:#141c2c;color:#c9d7ec}
#ide #assetBody QMenuBar::item:selected {background:#304364}
#ide #assetBody QLineEdit, #ide #assetBody QSpinBox, #ide #assetBody QDoubleSpinBox,
#ide #assetBody QListWidget {background:#0d1421;color:#dce5f3;selection-background-color:#314e80}
#ide #assetBody QToolButton {padding:3px}
#ide #assetBody QToolButton:checked {background:#375d9e}
#ide QLabel#paneTitle {background:#192132;font-weight:bold;padding:8px;color:#e2edff}
#ide QTreeWidget#projectFiles {background:#121927;color:#dae3f4;border:none;outline:none}
#ide QTreeWidget#projectFiles::item {height:29px;padding:0 3px}
#ide QTreeWidget#projectFiles::item:selected {background:#293e61;color:#edf4ff}
#ide QTreeWidget#projectFiles::item:hover {background:#21314b}
#ide QSplitter::handle {background:#28334a}
#ide QTabWidget#documents::pane {border:0;background:#0d111b}
#ide QTabBar#documentBar::tab {background:#171e2c;color:#a9bad2;border-right:1px solid #293245;padding:8px 10px;border-top:2px solid transparent}
#ide QTabBar#documentBar::tab:selected {background:#0d111b;color:white;border-top-color:#628fff}
#ide QTabBar#documentBar QLabel#compressionTag {background:transparent;color:#8394b0}
#ide QPlainTextEdit#console {background:#111824;color:#b8c9df;border:0;padding:5px}
)";
