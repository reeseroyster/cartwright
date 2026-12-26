// A narrow C door into the vendored xdelta3 decoder, so its headers stay out
// of the C++ code.
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Returns NULL on success or a static message on failure.
const char *xdelta_decode(const uint8_t *patch, size_t patch_size, const uint8_t *source, size_t source_size,
                          size_t max_output, void (*write)(void *ctx, const uint8_t *data, size_t size), void *ctx);
#ifdef __cplusplus
}
#endif
