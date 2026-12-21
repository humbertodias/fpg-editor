#pragma once
#include "projectasset.h"
class BitmapFont;
void showFontEditor(QWidget *parent, BitmapFont font, const QString &name);
QWidget *fontTab(AssetTab *, BitmapFont);
void generateFont(QWidget *parent);
