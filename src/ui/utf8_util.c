/**
 * @file utf8_util.c
 * @brief Implementation of UTF-8 codepoint decoding and terminal column padding.
 *
 * Decodes RFC 3629 UTF-8 sequences into Unicode scalar codepoints and measures
 * terminal cell width via wcwidth() with a locale-independent Unicode UAX #11
 * fallback so alignment stays exact even under minimal 'C' locales.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
#endif

#include "ui/utf8_util.h"
#include <stdint.h>
#include <wchar.h>

/**
 * @brief Decode a single UTF-8 codepoint from a byte stream.
 *
 * @param[in]  s         Pointer to non-empty byte stream.
 * @param[out] out_cp    Decoded Unicode scalar value (or 0xFFFD on invalid byte).
 * @return Number of bytes consumed (>= 1).
 */
static size_t decode_utf8_codepoint(const unsigned char *s, uint32_t *out_cp)
{
    unsigned char b0 = s[0];

    /* 1-byte ASCII (0x00 .. 0x7F) */
    if (b0 < 0x80) {
        *out_cp = (uint32_t)b0;
        return 1;
    }

    /* 2-byte sequence (U+0080 .. U+07FF, e.g. 'å', 'ä', 'ö') */
    if ((b0 & 0xE0) == 0xC0 && b0 >= 0xC2) {
        if ((s[1] & 0xC0) == 0x80) {
            *out_cp = ((uint32_t)(b0 & 0x1F) << 6) |
                      (uint32_t)(s[1] & 0x3F);
            return 2;
        }
        *out_cp = 0xFFFD;
        return 1;
    }

    /* 3-byte sequence (U+0800 .. U+FFFF) */
    if ((b0 & 0xF0) == 0xE0) {
        if ((s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
            uint32_t cp = ((uint32_t)(b0 & 0x0F) << 12) |
                          ((uint32_t)(s[1] & 0x3F) << 6) |
                          (uint32_t)(s[2] & 0x3F);
            /* Reject overlong encodings and UTF-16 surrogates */
            if (cp >= 0x0800 && (cp < 0xD800 || cp > 0xDFFF)) {
                *out_cp = cp;
                return 3;
            }
        }
        *out_cp = 0xFFFD;
        return 1;
    }

    /* 4-byte sequence (U+10000 .. U+10FFFF) */
    if ((b0 & 0xF8) == 0xF0 && b0 <= 0xF4) {
        if ((s[1] & 0xC0) == 0x80 &&
            (s[2] & 0xC0) == 0x80 &&
            (s[3] & 0xC0) == 0x80) {
            uint32_t cp = ((uint32_t)(b0 & 0x07) << 18) |
                          ((uint32_t)(s[1] & 0x3F) << 12) |
                          ((uint32_t)(s[2] & 0x3F) << 6) |
                          (uint32_t)(s[3] & 0x3F);
            if (cp >= 0x10000 && cp <= 0x10FFFF) {
                *out_cp = cp;
                return 4;
            }
        }
        *out_cp = 0xFFFD;
        return 1;
    }

    /* Malformed stray byte: consume 1 byte */
    *out_cp = 0xFFFD;
    return 1;
}

/**
 * @brief Locale-independent Unicode cell width fallback (UAX #11 East Asian Wide).
 */
static int fallback_unicode_width(uint32_t cp)
{
    /* C0/C1 control characters and DEL */
    if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0)) {
        return 0;
    }

    /* Common zero-width combining diacritical marks & format characters */
    if ((cp >= 0x0300 && cp <= 0x036F) ||
        (cp >= 0x1AB0 && cp <= 0x1AFF) ||
        (cp >= 0x1DC0 && cp <= 0x1DFF) ||
        (cp >= 0x200B && cp <= 0x200F) ||
        (cp >= 0x20D0 && cp <= 0x20FF) ||
        (cp >= 0xFE00 && cp <= 0xFE0F) ||
        (cp >= 0xFE20 && cp <= 0xFE2F) ||
        cp == 0xFEFF) {
        return 0;
    }

    /* East Asian Wide / Fullwidth / CJK / Hangul / Pictographs */
    if (cp >= 0x1100 &&
        (cp <= 0x115F ||
         cp == 0x2329 || cp == 0x232A ||
         (cp >= 0x2E80 && cp <= 0xA4CF && cp != 0x303F) ||
         (cp >= 0xAC00 && cp <= 0xD7A3) ||
         (cp >= 0xF900 && cp <= 0xFAFF) ||
         (cp >= 0xFE10 && cp <= 0xFE19) ||
         (cp >= 0xFE30 && cp <= 0xFE6F) ||
         (cp >= 0xFF00 && cp <= 0xFF60) ||
         (cp >= 0xFFE0 && cp <= 0xFFE6) ||
         (cp >= 0x1F300 && cp <= 0x1FAFF) ||
         (cp >= 0x20000 && cp <= 0x3FFFD))) {
        return 2;
    }

    return 1;
}

/**
 * @brief Determine terminal display columns occupied by a Unicode codepoint.
 */
static int codepoint_display_width(uint32_t cp)
{
    if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0)) {
        return 0;
    }

    /* Query system wcwidth first when running under a UTF-8 locale */
    int w = wcwidth((wchar_t)cp);
    if (w >= 0) {
        return w;
    }

    /* Fallback when running under 'C'/'POSIX' locale */
    return fallback_unicode_width(cp);
}

int gt_utf8_display_width(const char *str)
{
    if (!str) {
        return 0;
    }

    int cols = 0;
    const unsigned char *p = (const unsigned char *)str;
    while (*p != '\0') {
        uint32_t cp = 0;
        size_t adv = decode_utf8_codepoint(p, &cp);
        cols += codepoint_display_width(cp);
        p += adv;
    }
    return cols;
}

int gt_utf8_format_col(const char *src, int target_cols, bool pad_right,
                       char *dst, size_t dst_cap)
{
    if (!dst || dst_cap == 0) {
        return 0;
    }

    dst[0] = '\0';
    if (target_cols <= 0) {
        return 0;
    }

    size_t out_bytes = 0;
    int cols_used = 0;

    if (src) {
        const unsigned char *p = (const unsigned char *)src;
        while (*p != '\0') {
            uint32_t cp = 0;
            size_t adv = decode_utf8_codepoint(p, &cp);
            int w = codepoint_display_width(cp);

            /* Stop if this character would overflow target display columns */
            if (cols_used + w > target_cols) {
                break;
            }

            /* Stop if output byte buffer lacks capacity */
            if (out_bytes + adv + 1 > dst_cap) {
                break;
            }

            if (cp == 0xFFFD && adv == 1 && *p >= 0x80) {
                /* Replace invalid stray byte with ASCII '?' so terminal stays clean */
                dst[out_bytes++] = '?';
            } else {
                for (size_t i = 0; i < adv; i++) {
                    dst[out_bytes++] = (char)p[i];
                }
            }

            cols_used += w;
            p += adv;
        }
    }

    /* Pad remaining display columns with ASCII spaces if requested */
    if (pad_right) {
        while (cols_used < target_cols && out_bytes + 1 < dst_cap) {
            dst[out_bytes++] = ' ';
            cols_used++;
        }
    }

    dst[out_bytes] = '\0';
    return cols_used;
}
