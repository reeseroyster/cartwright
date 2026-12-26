// xdelta3.h picks a POSIX level, so it goes before any system header.
#include "xdelta3.h"
#include "xdelta_bridge.h"
#include <string.h>

const char *xdelta_decode(const uint8_t *patch, size_t patch_size, const uint8_t *source, size_t source_size,
                          size_t max_output, void (*write)(void *, const uint8_t *, size_t), void *ctx) {
    static _Thread_local char message[160];
    xd3_stream stream;
    xd3_config config;
    xd3_source src;
    size_t produced = 0, fed = 0;
    const char *error = NULL;
    int ret;

    memset(&stream, 0, sizeof stream);
    memset(&src, 0, sizeof src);
    xd3_init_config(&config, 0);
    config.winsize = XD3_DEFAULT_WINSIZE;
    if (xd3_config_stream(&stream, &config) != 0) return "out of memory";

    /* The whole source is one block, so the decoder never asks for another. */
    src.blksize = (usize_t) source_size;
    src.curblkno = 0;
    src.curblk = source;
    src.onblk = (usize_t) source_size;
    src.max_winsize = source_size;
    if (xd3_set_source_and_size(&stream, &src, source_size) != 0) {
        xd3_free_stream(&stream);
        return "out of memory";
    }

    while (!error) {
        ret = xd3_decode_input(&stream);
        if (ret == XD3_INPUT) {
            size_t n = patch_size - fed;
            if (n == 0) break;
            if (n > (1u << 20)) n = 1u << 20;
            if (fed + n == patch_size) xd3_set_flags(&stream, XD3_FLUSH | stream.flags);
            xd3_avail_input(&stream, patch + fed, (usize_t) n);
            fed += n;
        } else if (ret == XD3_OUTPUT) {
            produced += stream.avail_out;
            if (produced > max_output) error = "the output is too large";
            else write(ctx, stream.next_out, stream.avail_out);
            xd3_consume_output(&stream);
        } else if (ret == XD3_GOTHEADER || ret == XD3_WINSTART || ret == XD3_WINFINISH) {
            continue;
        } else if (ret == XD3_GETSRCBLK) {
            error = "it reads past the end of the source";
        } else {
            strncpy(message, stream.msg ? stream.msg : xd3_strerror(ret), sizeof message - 1);
            message[sizeof message - 1] = 0;
            error = message;
        }
    }
    if (!error && xd3_close_stream(&stream) != 0) error = "it is cut short";
    xd3_free_stream(&stream);
    return error;
}
