#pragma once
#include "projectasset.h"
class BitmapFont;
void showFontEditor(QWidget *parent, BitmapFont font, const QString &name, bool gzip = false);
QWidget *fontTab(AssetTab *, BitmapFont);
void generateFont(QWidget *parent, std::function<void(QByteArray)> generated = {});
