/*
 * Chunky 10px futuristic arcade bitmap font & gradient sprite synthesizer
 * for localized HUD event popup banners (Russian and custom lang/*.json overrides).
 *
 * Synthesizes authentic ARGB4444 CSprite bitmaps with vertical neon-to-white
 * gradients and automatic centered 2-line wrapping, matching the style, alpha
 * translucency, zoom-out fade animation, and HD sprite upscaling (4xBRZ/6xBRZ/etc.)
 * of the original N-Gage banner sprites.
 */
#ifndef SNAKES_BANNER_FONT_H
#define SNAKES_BANNER_FONT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef struct {
    uint16_t cp;       /* Uppercase Unicode codepoint */
    uint8_t  w;        /* Glyph width in pixels (4..16) */
    uint8_t  accent;   /* 0=none, 1=breve, 2=diaeresis, 3=acute, 4=grave, 5=tilde, 6=circumflex */
    uint16_t rows[10]; /* 10 rows; bit (w - 1 - x) is pixel (x, y) */
} BannerGlyph;

/* Compact bit-pattern macros for readable 10-row glyph bitmaps (MSB = left pixel) */
#define BG_R(b) ((uint16_t)(b))

static const BannerGlyph k_banner_glyphs[] = {
    /* ==================== Cyrillic Uppercase (А-Я, Ё) ==================== */
    { 0x0410u, 12, 0, { /* А */
        0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0xFFF, 0xF0F, 0xF0F
    }},
    { 0x0411u, 12, 0, { /* Б */
        0xFFF, 0xFFF, 0xF00, 0xF00, 0xFFC, 0xFFF, 0xF0F, 0xF0F, 0xFFF, 0xFFC
    }},
    { 0x0412u, 12, 0, { /* В */
        0xFFC, 0xFFF, 0xF0F, 0xF0F, 0xFFC, 0xFFC, 0xF0F, 0xF0F, 0xFFF, 0xFFC
    }},
    { 0x0413u, 12, 0, { /* Г */
        0xFFF, 0xFFF, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00
    }},
    { 0x0414u, 14, 0, { /* Д */
        0x0FFC, 0x0FFC, 0x0F3C, 0x0F3C, 0x0F3C, 0x0F3C, 0x3FFF, 0x3FFF, 0x3807, 0x3807
    }},
    { 0x0415u, 12, 0, { /* Е */
        0xFFF, 0xFFF, 0xF00, 0xF00, 0xFF0, 0xFF0, 0xF00, 0xF00, 0xFFF, 0xFFF
    }},
    { 0x0401u, 12, 2, { /* Ё */
        0xFFF, 0xFFF, 0xF00, 0xF00, 0xFF0, 0xFF0, 0xF00, 0xF00, 0xFFF, 0xFFF
    }},
    { 0x0416u, 16, 0, { /* Ж */
        0xF3CF, 0xF3CF, 0x3FFC, 0x3FFC, 0x0FF0, 0x0FF0, 0x3FFC, 0x3FFC, 0xF3CF, 0xF3CF
    }},
    { 0x0417u, 12, 0, { /* З */
        0x3FC, 0xFFF, 0x00F, 0x00F, 0x0FC, 0x0FC, 0x00F, 0x00F, 0xFFF, 0x3FC
    }},
    { 0x0418u, 12, 0, { /* И */
        0xF0F, 0xF0F, 0xF3F, 0xF3F, 0xFFF, 0xFFF, 0xFCF, 0xFCF, 0xF0F, 0xF0F
    }},
    { 0x0419u, 12, 1, { /* Й */
        0xF0F, 0xF0F, 0xF3F, 0xF3F, 0xFFF, 0xFFF, 0xFCF, 0xFCF, 0xF0F, 0xF0F
    }},
    { 0x041Au, 12, 0, { /* К */
        0xF0F, 0xF0F, 0xF3C, 0xF3C, 0xFF0, 0xFF0, 0xF3C, 0xF3C, 0xF0F, 0xF0F
    }},
    { 0x041Bu, 12, 0, { /* Л */
        0x3FF, 0x3FF, 0x3CF, 0x3CF, 0x3CF, 0x3CF, 0x3CF, 0x3CF, 0xFCF, 0xF0F
    }},
    { 0x041Cu, 16, 0, { /* М */
        0xF00F, 0xFC3F, 0xFFFF, 0xFFFF, 0xF3CF, 0xF00F, 0xF00F, 0xF00F, 0xF00F, 0xF00F
    }},
    { 0x041Du, 12, 0, { /* Н */
        0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F
    }},
    { 0x041Eu, 12, 0, { /* О */
        0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FC
    }},
    { 0x041Fu, 12, 0, { /* П */
        0xFFF, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F
    }},
    { 0x0420u, 12, 0, { /* Р */
        0xFFC, 0xFFF, 0xF0F, 0xF0F, 0xFFF, 0xFFC, 0xF00, 0xF00, 0xF00, 0xF00
    }},
    { 0x0421u, 12, 0, { /* С */
        0x3FC, 0xFFF, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xFFF, 0x3FC
    }},
    { 0x0422u, 12, 0, { /* Т */
        0xFFF, 0xFFF, 0x0F0, 0x0F0, 0x0F0, 0x0F0, 0x0F0, 0x0F0, 0x0F0, 0x0F0
    }},
    { 0x0423u, 12, 0, { /* У */
        0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FF, 0x00F, 0x00F, 0xFFF, 0xFFC
    }},
    { 0x0424u, 12, 0, { /* Ф */
        0x0F0, 0x3FC, 0xFFF, 0xEF7, 0xEF7, 0xEF7, 0xFFF, 0x3FC, 0x0F0, 0x0F0
    }},
    { 0x0425u, 12, 0, { /* Х */
        0xF0F, 0xF0F, 0x3FC, 0x3FC, 0x0F0, 0x0F0, 0x3FC, 0x3FC, 0xF0F, 0xF0F
    }},
    { 0x0426u, 14, 0, { /* Ц */
        0x3C3C, 0x3C3C, 0x3C3C, 0x3C3C, 0x3C3C, 0x3C3C, 0x3FFF, 0x3FFF, 0x0007, 0x0007
    }},
    { 0x0427u, 12, 0, { /* Ч */
        0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FF, 0x00F, 0x00F, 0x00F, 0x00F
    }},
    { 0x0428u, 14, 0, { /* Ш */
        0x39E7, 0x39E7, 0x39E7, 0x39E7, 0x39E7, 0x39E7, 0x39E7, 0x39E7, 0x3FFF, 0x3FFF
    }},
    { 0x0429u, 15, 0, { /* Щ */
        0x739C, 0x739C, 0x739C, 0x739C, 0x739C, 0x739C, 0x7FFF, 0x7FFF, 0x0007, 0x0007
    }},
    { 0x042Au, 14, 0, { /* Ъ */
        0x3F00, 0x3F00, 0x0700, 0x0700, 0x07FC, 0x07FE, 0x070F, 0x070F, 0x07FE, 0x07FC
    }},
    { 0x042Bu, 14, 0, { /* Ы */
        0x3807, 0x3807, 0x3807, 0x3807, 0x3FC7, 0x3FE7, 0x38E7, 0x38E7, 0x3FE7, 0x3FC7
    }},
    { 0x042Cu, 12, 0, { /* Ь */
        0xF00, 0xF00, 0xF00, 0xF00, 0xFFC, 0xFFF, 0xF0F, 0xF0F, 0xFFF, 0xFFC
    }},
    { 0x042Du, 12, 0, { /* Э */
        0x3FC, 0xFFF, 0x00F, 0x00F, 0x0FF, 0x0FF, 0x00F, 0x00F, 0xFFF, 0x3FC
    }},
    { 0x042Eu, 14, 0, { /* Ю */
        0x38FC, 0x39FE, 0x39C7, 0x39C7, 0x3FC7, 0x3FC7, 0x39C7, 0x39C7, 0x39FE, 0x38FC
    }},
    { 0x042Fu, 12, 0, { /* Я */
        0x3FF, 0xFFF, 0xF0F, 0xF0F, 0xFFF, 0x3FF, 0x3CF, 0x3CF, 0xF0F, 0xF0F
    }},

    /* ==================== Latin Uppercase (A-Z) ==================== */
    { 'A', 12, 0, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0xFFF, 0xF0F, 0xF0F }},
    { 'B', 12, 0, { 0xFFC, 0xFFF, 0xF0F, 0xF0F, 0xFFC, 0xFFC, 0xF0F, 0xF0F, 0xFFF, 0xFFC }},
    { 'C', 12, 0, { 0x3FC, 0xFFF, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xFFF, 0x3FC }},
    { 'D', 12, 0, { 0xFFC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0xFFC }},
    { 'E', 12, 0, { 0xFFF, 0xFFF, 0xF00, 0xF00, 0xFF0, 0xFF0, 0xF00, 0xF00, 0xFFF, 0xFFF }},
    { 'F', 12, 0, { 0xFFF, 0xFFF, 0xF00, 0xF00, 0xFF0, 0xFF0, 0xF00, 0xF00, 0xF00, 0xF00 }},
    { 'G', 12, 0, { 0x3FC, 0xFFF, 0xF00, 0xF00, 0xF3F, 0xF3F, 0xF0F, 0xF0F, 0xFFF, 0x3FF }},
    { 'H', 12, 0, { 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F }},
    { 'I',  4, 0, { 0xF,   0xF,   0xF,   0xF,   0xF,   0xF,   0xF,   0xF,   0xF,   0xF   }},
    { 'J', 12, 0, { 0x00F, 0x00F, 0x00F, 0x00F, 0x00F, 0x00F, 0xF0F, 0xF0F, 0xFFF, 0x3FC }},
    { 'K', 12, 0, { 0xF0F, 0xF0F, 0xF3C, 0xF3C, 0xFF0, 0xFF0, 0xF3C, 0xF3C, 0xF0F, 0xF0F }},
    { 'L', 10, 0, { 0x3C0, 0x3C0, 0x3C0, 0x3C0, 0x3C0, 0x3C0, 0x3C0, 0x3C0, 0x3FF, 0x3FF }},
    { 'M', 16, 0, { 0xF00F,0xFC3F,0xFFFF,0xFFFF,0xF3CF,0xF00F,0xF00F,0xF00F,0xF00F,0xF00F}},
    { 'N', 12, 0, { 0xF0F, 0xF0F, 0xFCF, 0xFCF, 0xFFF, 0xFFF, 0xF3F, 0xF3F, 0xF0F, 0xF0F }},
    { 'O', 12, 0, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FC }},
    { 'P', 12, 0, { 0xFFC, 0xFFF, 0xF0F, 0xF0F, 0xFFF, 0xFFC, 0xF00, 0xF00, 0xF00, 0xF00 }},
    { 'Q', 12, 0, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF3F, 0xF3F, 0xFFF, 0x3FF }},
    { 'R', 12, 0, { 0xFFC, 0xFFF, 0xF0F, 0xF0F, 0xFFC, 0xFFC, 0xF3C, 0xF3C, 0xF0F, 0xF0F }},
    { 'S', 12, 0, { 0x3FC, 0xFFF, 0xF00, 0xF00, 0xFFC, 0x3FF, 0x00F, 0x00F, 0xFFF, 0x3FC }},
    { 'T', 12, 0, { 0xFFF, 0xFFF, 0x0F0, 0x0F0, 0x0F0, 0x0F0, 0x0F0, 0x0F0, 0x0F0, 0x0F0 }},
    { 'U', 12, 0, { 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FC }},
    { 'V', 12, 0, { 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0x3FC, 0x3FC, 0x0F0, 0x0F0 }},
    { 'W', 16, 0, { 0xF00F,0xF00F,0xF00F,0xF00F,0xF00F,0xF3CF,0xFFFF,0xFFFF,0xFC3F,0xF00F}},
    { 'X', 12, 0, { 0xF0F, 0xF0F, 0x3FC, 0x3FC, 0x0F0, 0x0F0, 0x3FC, 0x3FC, 0xF0F, 0xF0F }},
    { 'Y', 12, 0, { 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0x3FC, 0x3FC, 0x0F0, 0x0F0, 0x0F0, 0x0F0 }},
    { 'Z', 12, 0, { 0xFFF, 0xFFF, 0x03F, 0x03F, 0x0FC, 0x3F0, 0xFC0, 0xFC0, 0xFFF, 0xFFF }},

    /* ==================== Latin-1 Accented Uppercase ==================== */
    { 0x00C0u, 12, 4, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0xFFF, 0xF0F, 0xF0F }}, /* À */
    { 0x00C1u, 12, 3, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0xFFF, 0xF0F, 0xF0F }}, /* Á */
    { 0x00C2u, 12, 6, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0xFFF, 0xF0F, 0xF0F }}, /* Â */
    { 0x00C4u, 12, 2, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0xFFF, 0xF0F, 0xF0F }}, /* Ä */
    { 0x00C7u, 12, 0, { 0x3FC, 0xFFF, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xFFF, 0x3FC }}, /* Ç */
    { 0x00C8u, 12, 4, { 0xFFF, 0xFFF, 0xF00, 0xF00, 0xFF0, 0xFF0, 0xF00, 0xF00, 0xFFF, 0xFFF }}, /* È */
    { 0x00C9u, 12, 3, { 0xFFF, 0xFFF, 0xF00, 0xF00, 0xFF0, 0xFF0, 0xF00, 0xF00, 0xFFF, 0xFFF }}, /* É */
    { 0x00CAu, 12, 6, { 0xFFF, 0xFFF, 0xF00, 0xF00, 0xFF0, 0xFF0, 0xF00, 0xF00, 0xFFF, 0xFFF }}, /* Ê */
    { 0x00CDu,  4, 3, { 0xF,   0xF,   0xF,   0xF,   0xF,   0xF,   0xF,   0xF,   0xF,   0xF   }}, /* Í */
    { 0x00D1u, 12, 5, { 0xF0F, 0xF0F, 0xFCF, 0xFCF, 0xFFF, 0xFFF, 0xF3F, 0xF3F, 0xF0F, 0xF0F }}, /* Ñ */
    { 0x00D3u, 12, 3, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FC }}, /* Ó */
    { 0x00D4u, 12, 6, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FC }}, /* Ô */
    { 0x00D6u, 12, 2, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FC }}, /* Ö */
    { 0x00DAu, 12, 3, { 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FC }}, /* Ú */
    { 0x00DCu, 12, 2, { 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FC }}, /* Ü */

    /* ==================== Digits & Punctuation ==================== */
    { '0', 12, 0, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0x3FC }},
    { '1',  8, 0, { 0x3C,  0xFC,  0xFC,  0x3C,  0x3C,  0x3C,  0x3C,  0x3C,  0xFF,  0xFF  }},
    { '2', 12, 0, { 0x3FC, 0xFFF, 0x00F, 0x00F, 0x3FF, 0xFFC, 0xF00, 0xF00, 0xFFF, 0xFFF }},
    { '3', 12, 0, { 0x3FC, 0xFFF, 0x00F, 0x00F, 0x0FC, 0x0FC, 0x00F, 0x00F, 0xFFF, 0x3FC }},
    { '4', 12, 0, { 0xF0F, 0xF0F, 0xF0F, 0xF0F, 0xFFF, 0xFFF, 0x00F, 0x00F, 0x00F, 0x00F }},
    { '5', 12, 0, { 0xFFF, 0xFFF, 0xF00, 0xF00, 0xFFC, 0xFFF, 0x00F, 0x00F, 0xFFF, 0xFFC }},
    { '6', 12, 0, { 0x3FC, 0xFFF, 0xF00, 0xF00, 0xFFC, 0xFFF, 0xF0F, 0xF0F, 0xFFF, 0x3FC }},
    { '7', 12, 0, { 0xFFF, 0xFFF, 0x00F, 0x00F, 0x03C, 0x03C, 0x0F0, 0x0F0, 0x0F0, 0x0F0 }},
    { '8', 12, 0, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0x3FC, 0x3FC, 0xF0F, 0xF0F, 0xFFF, 0x3FC }},
    { '9', 12, 0, { 0x3FC, 0xFFF, 0xF0F, 0xF0F, 0xFFF, 0x3FF, 0x00F, 0x00F, 0xFFF, 0x3FC }},
    { '+', 10, 0, { 0x000, 0x078, 0x078, 0x078, 0x3FF, 0x3FF, 0x078, 0x078, 0x078, 0x000 }},
    { '-',  8, 0, { 0x00,  0x00,  0x00,  0x00,  0xFF,  0xFF,  0x00,  0x00,  0x00,  0x00  }},
    { '!',  4, 0, { 0xF,   0xF,   0xF,   0xF,   0xF,   0xF,   0x0,   0x0,   0xF,   0xF   }},
    { '\'', 4, 0, { 0xF,   0xF,   0xF,   0xC,   0x0,   0x0,   0x0,   0x0,   0x0,   0x0   }},
    { '.',  4, 0, { 0x0,   0x0,   0x0,   0x0,   0x0,   0x0,   0x0,   0x0,   0xF,   0xF   }},
    { ':',  4, 0, { 0x0,   0x0,   0xF,   0xF,   0x0,   0x0,   0xF,   0xF,   0x0,   0x0   }},
    { '/',  8, 0, { 0x03,  0x03,  0x0C,  0x0C,  0x30,  0x30,  0xC0,  0xC0,  0xC0,  0xC0  }},
};

#undef BG_R

static inline uint16_t banner_fold_upper(uint16_t cp) {
    if (cp >= 'a' && cp <= 'z') return (uint16_t)(cp - 'a' + 'A');
    if (cp >= 0x0430u && cp <= 0x044Fu) return (uint16_t)(cp - 0x20u); /* а-я -> А-Я */
    if (cp == 0x0451u) return 0x0401u; /* ё -> Ё */
    if (cp >= 0x00E0u && cp <= 0x00FEu && cp != 0x00F7u) return (uint16_t)(cp - 0x20u);
    return cp;
}

static inline const BannerGlyph *banner_find_glyph(uint16_t cp) {
    cp = banner_fold_upper(cp);
    size_t n = sizeof(k_banner_glyphs) / sizeof(k_banner_glyphs[0]);
    for (size_t i = 0; i < n; i++) {
        if (k_banner_glyphs[i].cp == cp) return &k_banner_glyphs[i];
    }
    return NULL;
}

static inline void banner_measure_line(const uint16_t *u16, int len, int *out_w, int *out_h, bool *out_acc) {
    int w = 0;
    bool has_acc = false;
    for (int i = 0; i < len; i++) {
        if (u16[i] == ' ') {
            w += 6;
        } else {
            const BannerGlyph *g = banner_find_glyph(u16[i]);
            if (g) {
                w += g->w;
                if (g->accent != 0) has_acc = true;
            } else {
                w += 6;
            }
        }
        if (i + 1 < len && u16[i] != ' ' && u16[i + 1] != ' ') {
            w += 2;
        }
    }
    *out_w = w;
    *out_h = has_acc ? 13 : 10;
    *out_acc = has_acc;
}

/* Signature neon top RGB444 colors for the 11 HUD popup event banners (fading to white at bottom) */
static const uint16_t k_banner_top_rgb444[11] = {
    0x0B9Cu, /* 0: SHIELD       (soft magenta) */
    0x0C99u, /* 1: DRONE        (coral/peach) */
    0x0349u, /* 2: TUNNEL       (deep sky blue) */
    0x0E90u, /* 3: HYPERSPACE   (amber/orange) */
    0x05F1u, /* 4: ENERGY UP    (neon lime green) */
    0x0F03u, /* 5: ZERO ENERGY  (crimson red) */
    0x0FF1u, /* 6: ENERGY MAX   (bright yellow) */
    0x0BDAu, /* 7: BOOST UP     (pale mint-lavender) */
    0x0DF5u, /* 8: BOOST MAX    (yellow-lime) */
    0x0F00u, /* 9: TIME UP      (pure red) */
    0x01E9u  /* 10: LEVEL EVOLVE (electric cyan) */
};

static inline uint16_t banner_grad_color(uint16_t top_rgb444, int ry, int line_h) {
    int br = (top_rgb444 >> 8) & 0xF;
    int bg = (top_rgb444 >> 4) & 0xF;
    int bb =  top_rgb444       & 0xF;
    int denom = (line_h > 1) ? (line_h - 1) : 1;
    if (ry < 0) ry = 0;
    if (ry > denom) ry = denom;
    int r = br + ((15 - br) * ry + (denom / 2)) / denom;
    int g = bg + ((15 - bg) * ry + (denom / 2)) / denom;
    int b = bb + ((15 - bb) * ry + (denom / 2)) / denom;
    if (r > 15) r = 15;
    if (g > 15) g = 15;
    if (b > 15) b = 15;
    return (uint16_t)(0xF000u | ((uint32_t)r << 8) | ((uint32_t)g << 4) | (uint32_t)b);
}

static inline void banner_put_px(uint16_t *dst, int w, int h, int x, int y, uint16_t col) {
    if (x >= 0 && x < w && y >= 0 && y < h) {
        dst[y * w + x] = col;
    }
}

/* Compute final dimensions (W, H) and optional 2-line split for a UTF-16 banner string. */
static inline void banner_layout(const uint16_t *u16, int len,
                                 int *out_w, int *out_h,
                                 int *out_nlines, int line_off[2], int line_len[2],
                                 int line_w[2], int line_h[2], bool line_acc[2]) {
    while (len > 0 && u16[len - 1] == ' ') len--;
    int start = 0;
    while (start < len && u16[start] == ' ') start++;
    u16 += start;
    len -= start;

    if (len <= 0) {
        *out_w = 0; *out_h = 0; *out_nlines = 0;
        return;
    }

    int w0 = 0, h0 = 10;
    bool a0 = false;
    banner_measure_line(u16, len, &w0, &h0, &a0);

    int best_sp = -1;
    if (w0 > 168) {
        int mid = len / 2;
        int best_dist = len + 1;
        for (int i = 1; i < len - 1; i++) {
            if (u16[i] == ' ') {
                int d = (i > mid) ? (i - mid) : (mid - i);
                if (d < best_dist) { best_dist = d; best_sp = i; }
            }
        }
    }

    if (best_sp > 0) {
        int l0 = best_sp;
        while (l0 > 0 && u16[l0 - 1] == ' ') l0--;
        int s1 = best_sp + 1;
        while (s1 < len && u16[s1] == ' ') s1++;
        int l1 = len - s1;
        *out_nlines = 2;
        line_off[0] = start;      line_len[0] = l0;
        line_off[1] = start + s1; line_len[1] = l1;
        banner_measure_line(u16,      l0, &line_w[0], &line_h[0], &line_acc[0]);
        banner_measure_line(u16 + s1, l1, &line_w[1], &line_h[1], &line_acc[1]);
        int max_w = (line_w[0] > line_w[1]) ? line_w[0] : line_w[1];
        if (max_w > 176) max_w = 176;
        *out_w = max_w;
        *out_h = line_h[0] + 3 + line_h[1];
    } else {
        *out_nlines = 1;
        line_off[0] = start; line_len[0] = len;
        line_w[0] = w0; line_h[0] = h0; line_acc[0] = a0;
        *out_w = (w0 > 176) ? 176 : w0;
        *out_h = h0;
    }
}

/* Rasterize a laid-out UTF-16 banner string into an ARGB4444 pixel buffer (0x0000 = transparent). */
static inline void banner_rasterize(uint16_t *dst, int W, int H,
                                    const uint16_t *u16,
                                    int nlines, const int line_off[2], const int line_len[2],
                                    const int line_w[2], const int line_h[2], const bool line_acc[2],
                                    uint16_t top_rgb444) {
    memset(dst, 0, (size_t)(W * H) * sizeof(uint16_t));
    int y_off = 0;
    for (int li = 0; li < nlines; li++) {
        const uint16_t *s = u16 + line_off[li];
        int slen = line_len[li];
        int lw = line_w[li];
        int lh = line_h[li];
        bool lacc = line_acc[li];
        int body_y0 = y_off + (lacc ? 3 : 0);
        int x = (W - lw) / 2;

        for (int i = 0; i < slen; i++) {
            if (s[i] == ' ') {
                x += 6;
            } else {
                const BannerGlyph *g = banner_find_glyph(s[i]);
                if (!g) {
                    x += 6;
                } else {
                    int gw = g->w;
                    if (g->accent != 0 && lacc) {
                        int cx = x + (gw / 2);
                        uint16_t c0 = banner_grad_color(top_rgb444, 0, lh);
                        uint16_t c1 = banner_grad_color(top_rgb444, 1, lh);
                        if (g->accent == 1) { /* Breve (Й) */
                            banner_put_px(dst, W, H, cx - 4, y_off, c0);
                            banner_put_px(dst, W, H, cx - 3, y_off, c0);
                            banner_put_px(dst, W, H, cx + 2, y_off, c0);
                            banner_put_px(dst, W, H, cx + 3, y_off, c0);
                            for (int dx = -3; dx <= 2; dx++)
                                banner_put_px(dst, W, H, cx + dx, y_off + 1, c1);
                        } else if (g->accent == 2) { /* Diaeresis (Ё/Ä/Ö/Ü) */
                            static const int dx_pts[4] = { -4, -3, 2, 3 };
                            for (int k = 0; k < 4; k++) {
                                banner_put_px(dst, W, H, cx + dx_pts[k], y_off,     c0);
                                banner_put_px(dst, W, H, cx + dx_pts[k], y_off + 1, c1);
                            }
                        } else if (g->accent == 3) { /* Acute (É/Á/Ó/Í/Ú) */
                            banner_put_px(dst, W, H, cx + 1, y_off,     c0);
                            banner_put_px(dst, W, H, cx + 2, y_off,     c0);
                            banner_put_px(dst, W, H, cx - 1, y_off + 1, c1);
                            banner_put_px(dst, W, H, cx + 0, y_off + 1, c1);
                        } else if (g->accent == 4) { /* Grave (È/À) */
                            banner_put_px(dst, W, H, cx - 2, y_off,     c0);
                            banner_put_px(dst, W, H, cx - 1, y_off,     c0);
                            banner_put_px(dst, W, H, cx + 0, y_off + 1, c1);
                            banner_put_px(dst, W, H, cx + 1, y_off + 1, c1);
                        } else if (g->accent == 5) { /* Tilde (Ñ) */
                            for (int dx = -3; dx <= 0; dx++)
                                banner_put_px(dst, W, H, cx + dx, y_off, c0);
                            for (int dx = 0; dx <= 3; dx++)
                                banner_put_px(dst, W, H, cx + dx, y_off + 1, c1);
                        } else if (g->accent == 6) { /* Circumflex (Ê/Â/Ô) */
                            banner_put_px(dst, W, H, cx - 1, y_off,     c0);
                            banner_put_px(dst, W, H, cx + 0, y_off,     c0);
                            banner_put_px(dst, W, H, cx - 3, y_off + 1, c1);
                            banner_put_px(dst, W, H, cx - 2, y_off + 1, c1);
                            banner_put_px(dst, W, H, cx + 1, y_off + 1, c1);
                            banner_put_px(dst, W, H, cx + 2, y_off + 1, c1);
                        }
                    }
                    for (int gy = 0; gy < 10; gy++) {
                        uint16_t col = banner_grad_color(top_rgb444, (lacc ? 3 : 0) + gy, lh);
                        uint16_t row = g->rows[gy];
                        for (int gx = 0; gx < gw; gx++) {
                            if (row & (uint16_t)(1u << (gw - 1 - gx))) {
                                banner_put_px(dst, W, H, x + gx, body_y0 + gy, col);
                            }
                        }
                    }
                    x += gw;
                }
            }
            if (i + 1 < slen && s[i] != ' ' && s[i + 1] != ' ') {
                x += 2;
            }
        }
        y_off += lh + 3;
    }
}

#endif /* SNAKES_BANNER_FONT_H */
