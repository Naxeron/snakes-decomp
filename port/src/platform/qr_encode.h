#ifndef SNAKES_QR_ENCODE_H
#define SNAKES_QR_ENCODE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Maximum symbol dimension supported (Version 6 = 41x41 modules). */
#define SNAKES_QR_MAX_SIZE 41

typedef struct SnakesQrCode {
    int     size; /* width & height in modules (21, 25, 29, 33, 37, or 41) */
    uint8_t modules[SNAKES_QR_MAX_SIZE * SNAKES_QR_MAX_SIZE]; /* 1 = dark, 0 = light */
} SnakesQrCode;

/*
 * Encodes a UTF-8/ASCII payload (up to 106 bytes) into an ISO/IEC 18004
 * QR Code (Versions 1..6, Byte mode, ECC Level M, optimal mask 0..7).
 * Returns true on success.
 */
bool snakes_qr_encode_text(const char *text, SnakesQrCode *out);

static inline bool snakes_qr_get(const SnakesQrCode *qr, int x, int y) {
    if (!qr || x < 0 || y < 0 || x >= qr->size || y >= qr->size) return false;
    return qr->modules[y * qr->size + x] != 0;
}

#endif /* SNAKES_QR_ENCODE_H */
