#pragma once
#include "platform.h"

constexpr int JPEG_ERR_OK = 0, JPEG_PIXEL_FORMAT_RGB888 = 1, JPEG_SUBSAMPLE_420 = 2;
struct jpeg_enc_config_t { int width, height, src_type, subsampling, quality; };
#define DEFAULT_JPEG_ENC_CONFIG() {}
using jpeg_enc_handle_t = void*;
namespace host {
inline void (*encoding)() = nullptr;
inline unsigned encodes;
}  // namespace host
inline int jpeg_enc_open(const jpeg_enc_config_t* cfg, void** handle) {
  assert(cfg->width == 72 && cfg->height == 72 && cfg->src_type == JPEG_PIXEL_FORMAT_RGB888);
  assert(cfg->subsampling == JPEG_SUBSAMPLE_420 && cfg->quality > 0 && cfg->quality <= 100);
  if (host::fail == "jpeg") return -1;
  ++host::resources;
  *handle = &host::encodes;
  return JPEG_ERR_OK;
}
inline int jpeg_enc_close(void*) { --host::resources; return JPEG_ERR_OK; }
inline int jpeg_enc_process(void*, const uint8_t* src, size_t length, uint8_t* dst, size_t cap, int* n) {
  assert(length == 72 * 72 * 3 && cap > 0);
  if (host::fail == "encode") return -1;
  ++host::encodes;
  // Stand in for the encoder only. A single pixel identifies a solid test
  // image and distinguishes a cleared key from a non-black tile.
  if (host::encoding) host::encoding();
  dst[0] = src[0];
  *n = 1;
  return JPEG_ERR_OK;
}
