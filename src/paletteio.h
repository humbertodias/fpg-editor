#pragma once
#include "fpg.h"
#include <QImage>
namespace Pal {
enum Format { Div, Jasc, Microsoft };
QByteArray encode(const Bytes &rgb, Format format);
Bytes read(const QByteArray &data);
Bytes extract(const QByteArray &data);
Bytes fromImage(const QImage &image);
} // namespace Pal
