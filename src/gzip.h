#pragma once
#include "fpg.h"

// Compression belongs to the file boundary. Editors and history use raw bytes.
namespace Gzip {
bool detected(const Bytes &input);
Bytes unpack(const Bytes &input);
Bytes pack(const Bytes &input);
} // namespace Gzip
