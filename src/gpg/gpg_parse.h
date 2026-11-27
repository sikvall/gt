/**
 * @file gpg_parse.h
 * @brief Parser for machine-readable GPG --with-colons output.
 *
 * Parses public and secret key listings, user IDs, subkeys, fingerprints,
 * trust records, and capabilities into strongly-typed gt_keyring_t structures.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_GPG_PARSE_H
#define GT_GPG_PARSE_H

#include "model/key.h"
#include <stdbool.h>

/**
 * @brief Parse raw GPG --with-colons text output into a keyring container.
 *
 * Traverses line-by-line, unescaping escaped character sequences, and builds
 * the linked list of keys, UIDs, and subkeys.
 *
 * @param[in] colon_output Raw null-terminated text from GPG stdout.
 * @param[in,out] keyring Keyring container receiving parsed keys.
 * @return true on successful parse, false on malformed input.
 */
bool gt_gpg_parse_colons(const char *colon_output, gt_keyring_t *keyring);

/**
 * @brief Unescape GPG C-style and hex escapes in user ID strings.
 *
 * Replaces sequences like \\x3a with ':' and \\x5c with '\\'.
 *
 * @param[in] src Raw encoded string.
 * @param[out] dst Destination buffer.
 * @param[in] dst_size Maximum destination capacity.
 */
void gt_gpg_unescape_uid(const char *src, char *dst, size_t dst_size);

#endif /* GT_GPG_PARSE_H */
