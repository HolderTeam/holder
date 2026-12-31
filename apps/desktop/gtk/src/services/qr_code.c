#include "qrcodegen.h"

#include <glib.h>

/* A QR code of [text], a row at a time: a byte for each square, 1 for a dark one. NULL when it's too
 * long for one. */
GBytes *holder_qr_encode(const char *text, int *size) {
    uint8_t *working = g_malloc(qrcodegen_BUFFER_LEN_MAX);
    uint8_t *code = g_malloc(qrcodegen_BUFFER_LEN_MAX);
    GBytes *squares = NULL;
    *size = 0;
    if (qrcodegen_encodeText(text, working, code, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX,
                             qrcodegen_Mask_AUTO, true)) {
        *size = qrcodegen_getSize(code);
        guint8 *out = g_malloc((gsize)*size * (gsize)*size);
        for (int y = 0; y < *size; y++)
            for (int x = 0; x < *size; x++)
                out[y * *size + x] = qrcodegen_getModule(code, x, y) ? 1 : 0;
        squares = g_bytes_new_take(out, (gsize)*size * (gsize)*size);
    }
    g_free(working);
    g_free(code);
    return squares;
}
