/**
 * @file utf8_util.h
 * @brief UTF-8 display-column width calculation and column-aligned formatting.
 *
 * Solves column skewing in ncursesw tables and dialogs caused by multi-byte
 * UTF-8 characters (such as Swedish 'å', 'ä', 'ö', accented characters, and
 * wide CJK glyphs) where byte count (strlen/printf width) differs from actual
 * terminal character cell width.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_UI_UTF8_UTIL_H
#define GT_UI_UTF8_UTIL_H

#include <stdbool.h>
#include <stddef.h>

/**
 * @brief Compute the terminal display-column width of a UTF-8 string.
 *
 * For example, "Täpp" is 5 UTF-8 bytes ('ä' is 0xC3 0xA4) but occupies
 * 4 terminal columns; this function returns 4.
 *
 * @param[in] str Null-terminated UTF-8 string (may be NULL).
 * @return Number of terminal character cells occupied by str (>= 0).
 */
int gt_utf8_display_width(const char *str);

/**
 * @brief Format a UTF-8 string to fit an exact or maximum terminal column width.
 *
 * Copies whole UTF-8 codepoints from @p src into @p dst without ever splitting
 * a multi-byte character mid-sequence and without exceeding @p target_cols
 * terminal display columns. When @p pad_right is true, appends ASCII spaces
 * so the resulting string occupies *exactly* @p target_cols display columns.
 *
 * @param[in]  src         Source null-terminated UTF-8 string (may be NULL).
 * @param[in]  target_cols Desired display column width (>= 0).
 * @param[in]  pad_right   If true, pad with trailing spaces to reach target_cols.
 * @param[out] dst         Destination buffer receiving formatted UTF-8 string.
 * @param[in]  dst_cap     Byte capacity of destination buffer.
 * @return Number of terminal display columns written into @p dst.
 */
int gt_utf8_format_col(const char *src, int target_cols, bool pad_right,
                       char *dst, size_t dst_cap);

#endif /* GT_UI_UTF8_UTIL_H */
