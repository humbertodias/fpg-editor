#pragma once
#include "projectasset.h"
class BitmapFont;
void showFontEditor(QWidget *parent, BitmapFont font, const QString &name,
                    ProjectWriter write = {});
void generateFont(QWidget *parent);
