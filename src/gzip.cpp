#include "gzip.h"
#include <array>
#include <zlib.h>

namespace Gzip {
bool detected(const Bytes &input) {
  return input.size() >= 2 && input[0] == 0x1f && input[1] == 0x8b;
}

static Bytes process(const Bytes &input, bool compress) {
  if (input.empty() || input.size() > Archive::maxBytes)
    return {};
  z_stream stream{};
  constexpr int gzipWindow = MAX_WBITS + 16;
  int status = compress ? deflateInit2(&stream, 6, Z_DEFLATED, gzipWindow, 8,
                                       Z_DEFAULT_STRATEGY)
                        : inflateInit2(&stream, gzipWindow);
  if (status != Z_OK)
    return {};
  stream.next_in = const_cast<Bytef *>(input.data());
  stream.avail_in = static_cast<uInt>(input.size());
  std::array<Bytef, 16384> chunk;
  Bytes result;
  do {
    stream.next_out = chunk.data();
    stream.avail_out = chunk.size();
    status =
        compress ? deflate(&stream, Z_FINISH) : inflate(&stream, Z_NO_FLUSH);
    const auto produced = chunk.size() - stream.avail_out;
    if (produced > Archive::maxBytes - result.size() ||
        (status == Z_OK && !produced && !stream.avail_in)) {
      status = Z_BUF_ERROR;
      break;
    }
    result.insert(result.end(), chunk.begin(), chunk.begin() + produced);
  } while (status == Z_OK);
  // Require a single complete member, including a verified CRC and ISIZE.
  const bool complete = status == Z_STREAM_END && stream.avail_in == 0;
  if (compress)
    deflateEnd(&stream);
  else
    inflateEnd(&stream);
  if (!complete)
    return {};
  return result;
}

Bytes pack(const Bytes &input) { return process(input, true); }
Bytes unpack(const Bytes &input) {
  auto decoded = process(input, false);
  if (detected(decoded))
    return {};
  return decoded;
}
} // namespace Gzip
