/**
 * @file gpg_parse.c
 * @brief Implementation of GPG colon output parsing.
 *
 * Implements field extraction, string unescaping, timestamp conversion,
 * capability decoding, and hierarchical key graph construction.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "gpg/gpg_parse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/**
 * @brief Helper to resolve human-readable algorithm name from GPG numeric ID.
 */
static void resolve_algo_name(int algo_id, char *dst, size_t dst_len)
{
    const char *name = "Unknown";
    switch (algo_id) {
        case 1:  name = "RSA"; break;
        case 16: name = "ElGamal"; break;
        case 17: name = "DSA"; break;
        case 18: name = "ECDH"; break;
        case 19: name = "ECDSA"; break;
        case 22: name = "EdDSA"; break;
        default: name = "Pubkey"; break;
    }
    snprintf(dst, dst_len, "%s", name);
}

/**
 * @brief Helper to parse capability letters: [e]ncrypt, [s]ign, [c]ertify, [a]uthenticate.
 */
static void parse_capabilities(const char *caps, bool *enc, bool *sign, bool *cert, bool *auth)
{
    *enc = false; *sign = false; *cert = false; *auth = false;
    if (!caps) return;

    for (int i = 0; caps[i] != '\0'; i++) {
        char c = (char)tolower((unsigned char)caps[i]);
        if (c == 'e') *enc = true;
        else if (c == 's') *sign = true;
        else if (c == 'c') *cert = true;
        else if (c == 'a') *auth = true;
    }
}

void gt_gpg_unescape_uid(const char *src, char *dst, size_t dst_size)
{
    if (!src || !dst || dst_size == 0) return;

    size_t d = 0;
    for (size_t s = 0; src[s] != '\0' && d + 1 < dst_size; s++) {
        if (src[s] == '\\' && src[s + 1] == 'x' &&
            isxdigit((unsigned char)src[s + 2]) &&
            isxdigit((unsigned char)src[s + 3])) {
            char hex[3] = { src[s + 2], src[s + 3], '\0' };
            dst[d++] = (char)strtol(hex, NULL, 16);
            s += 3;
        } else if (src[s] == '\\' && src[s + 1] != '\0') {
            dst[d++] = src[++s];
        } else {
            dst[d++] = src[s];
        }
    }
    dst[d] = '\0';
}

/**
 * @brief Parse "Name (Comment) <email>" into its constituent parts.
 */
static void parse_uid_components(const char *full_uid, char *name, char *email, char *comment)
{
    name[0] = '\0';
    email[0] = '\0';
    comment[0] = '\0';

    if (!full_uid || full_uid[0] == '\0') return;

    const char *email_start = strchr(full_uid, '<');
    const char *email_end = email_start ? strchr(email_start, '>') : NULL;
    const char *comm_start = strchr(full_uid, '(');
    const char *comm_end = comm_start ? strchr(comm_start, ')') : NULL;

    if (email_start && email_end && email_end > email_start) {
        size_t elen = email_end - email_start - 1;
        if (elen >= GT_KEY_MAX_STR_LEN) elen = GT_KEY_MAX_STR_LEN - 1;
        memcpy(email, email_start + 1, elen);
        email[elen] = '\0';
    }

    if (comm_start && comm_end && comm_end > comm_start) {
        size_t clen = comm_end - comm_start - 1;
        if (clen >= GT_KEY_MAX_STR_LEN) clen = GT_KEY_MAX_STR_LEN - 1;
        memcpy(comment, comm_start + 1, clen);
        comment[clen] = '\0';
    }

    /* Extract name up to first '(' or '<' */
    const char *name_end = full_uid + strlen(full_uid);
    if (comm_start && comm_start < name_end) name_end = comm_start;
    if (email_start && email_start < name_end) name_end = email_start;

    /* Trim trailing spaces from name */
    while (name_end > full_uid && isspace((unsigned char)*(name_end - 1))) {
        name_end--;
    }

    size_t nlen = name_end - full_uid;
    if (nlen >= GT_KEY_MAX_STR_LEN) nlen = GT_KEY_MAX_STR_LEN - 1;
    memcpy(name, full_uid, nlen);
    name[nlen] = '\0';
}

bool gt_gpg_parse_colons(const char *colon_output, gt_keyring_t *keyring)
{
    if (!colon_output || !keyring) {
        return false;
    }

    const char *cursor = colon_output;
    gt_key_t *current_key = NULL;
    gt_subkey_t *last_subkey = NULL;
    bool current_has_upper_caps = false;

    while (*cursor != '\0') {
        /* Find line boundary */
        const char *next_line = strchr(cursor, '\n');
        size_t line_len = next_line ? (size_t)(next_line - cursor) : strlen(cursor);

        char line[2048];
        if (line_len >= sizeof(line)) {
            line_len = sizeof(line) - 1;
        }
        memcpy(line, cursor, line_len);
        line[line_len] = '\0';

        cursor = next_line ? (next_line + 1) : (cursor + line_len);

        /* Split colon-delimited tokens */
        char *fields[20];
        int nfields = 0;
        char *token = line;

        while (token && nfields < 20) {
            fields[nfields++] = token;
            char *next_token = strchr(token, ':');
            if (next_token) {
                *next_token = '\0';
                token = next_token + 1;
            } else {
                token = NULL;
            }
        }

        if (nfields < 2) continue;

        const char *type = fields[0];

        /* Case 1: Primary Public Key (pub) or Secret Key (sec) */
        if (strcmp(type, "pub") == 0 || strcmp(type, "sec") == 0) {
            gt_key_type_t ktype = (strcmp(type, "sec") == 0) ? GT_KEY_TYPE_SECRET : GT_KEY_TYPE_PUBLIC;
            current_key = gt_key_new(ktype);
            if (!current_key) continue;

            if (nfields > 1 && fields[1][0]) current_key->validity = gt_trust_from_code(fields[1][0]);
            if (nfields > 2 && fields[2][0]) current_key->key_length = atoi(fields[2]);
            if (nfields > 3 && fields[3][0]) {
                current_key->algo_id = atoi(fields[3]);
                resolve_algo_name(current_key->algo_id, current_key->algo_name, sizeof(current_key->algo_name));
            }
            if (nfields > 4 && fields[4][0]) {
                strncpy(current_key->key_id, fields[4], sizeof(current_key->key_id) - 1);
            }
            if (nfields > 5 && fields[5][0]) current_key->created_time = (time_t)strtoll(fields[5], NULL, 10);
            if (nfields > 6 && fields[6][0]) current_key->expires_time = (time_t)strtoll(fields[6], NULL, 10);
            if (nfields > 8 && fields[8][0]) current_key->ownertrust = gt_trust_from_code(fields[8][0]);

            if (nfields > 11) {
                parse_capabilities(fields[11], &current_key->can_encrypt,
                                   &current_key->can_sign, &current_key->can_certify,
                                   &current_key->can_authenticate);

                /*
                 * In GnuPG --with-colons, UPPERCASE capability letters ('E', 'S',
                 * 'C', 'A') on the primary pub/sec record indicate whole-key
                 * USABLE capabilities (accounting for subkeys, expiration,
                 * revocation, and disabled flag 'D').
                 */
                bool is_dead = (current_key->validity == GT_TRUST_EXPIRED ||
                                current_key->validity == GT_TRUST_REVOKED ||
                                strchr(fields[11], 'D') != NULL);
                bool has_upper_summary = (strchr(fields[11], 'E') != NULL ||
                                          strchr(fields[11], 'S') != NULL ||
                                          strchr(fields[11], 'C') != NULL ||
                                          strchr(fields[11], 'A') != NULL);
                current_has_upper_caps = has_upper_summary;
                if (!is_dead) {
                    if (has_upper_summary) {
                        current_key->usable_encrypt = (strchr(fields[11], 'E') != NULL);
                        current_key->usable_sign    = (strchr(fields[11], 'S') != NULL);
                    } else {
                        current_key->usable_encrypt = current_key->can_encrypt;
                        current_key->usable_sign    = current_key->can_sign;
                    }
                }
            } else {
                current_has_upper_caps = false;
            }

            gt_keyring_add(keyring, current_key);
            last_subkey = NULL;
        }
        /* Case 2: Fingerprint record (fpr) */
        else if (strcmp(type, "fpr") == 0 && current_key) {
            if (nfields > 9 && fields[9][0]) {
                if (last_subkey && last_subkey->fingerprint[0] == '\0') {
                    strncpy(last_subkey->fingerprint, fields[9], sizeof(last_subkey->fingerprint) - 1);
                } else if (current_key->fingerprint[0] == '\0') {
                    strncpy(current_key->fingerprint, fields[9], sizeof(current_key->fingerprint) - 1);
                }
            }
        }
        /* Case 3: User ID record (uid) */
        else if (strcmp(type, "uid") == 0 && current_key) {
            gt_uid_t *new_uid = (gt_uid_t *)calloc(1, sizeof(gt_uid_t));
            if (new_uid) {
                if (nfields > 1 && fields[1][0]) {
                    new_uid->validity = gt_trust_from_code(fields[1][0]);
                }
                if (nfields > 9 && fields[9][0]) {
                    gt_gpg_unescape_uid(fields[9], new_uid->uid_string, sizeof(new_uid->uid_string));
                    parse_uid_components(new_uid->uid_string, new_uid->name, new_uid->email, new_uid->comment);
                }

                /* Append to key's UID list */
                if (!current_key->uids) {
                    current_key->uids = new_uid;
                } else {
                    gt_uid_t *u = current_key->uids;
                    while (u->next) u = u->next;
                    u->next = new_uid;
                }
            }
        }
        /* Case 4: Subkey record (sub / ssb) */
        else if ((strcmp(type, "sub") == 0 || strcmp(type, "ssb") == 0) && current_key) {
            gt_subkey_t *sub = (gt_subkey_t *)calloc(1, sizeof(gt_subkey_t));
            if (sub) {
                sub->is_secret = (strcmp(type, "ssb") == 0);
                if (nfields > 1 && fields[1][0]) sub->trust = gt_trust_from_code(fields[1][0]);
                if (nfields > 2 && fields[2][0]) sub->key_length = atoi(fields[2]);
                if (nfields > 3 && fields[3][0]) {
                    sub->algo_id = atoi(fields[3]);
                    resolve_algo_name(sub->algo_id, sub->algo_name, sizeof(sub->algo_name));
                }
                if (nfields > 4 && fields[4][0]) {
                    strncpy(sub->key_id, fields[4], sizeof(sub->key_id) - 1);
                }
                if (nfields > 5 && fields[5][0]) sub->created_time = (time_t)strtoll(fields[5], NULL, 10);
                if (nfields > 6 && fields[6][0]) sub->expires_time = (time_t)strtoll(fields[6], NULL, 10);

                if (nfields > 11) {
                    parse_capabilities(fields[11], &sub->can_encrypt,
                                       &sub->can_sign, &sub->can_certify,
                                       &sub->can_authenticate);
                    /* Propagate usable subkey capability only if primary lacked uppercase summary */
                    if (!current_has_upper_caps &&
                        sub->trust != GT_TRUST_EXPIRED && sub->trust != GT_TRUST_REVOKED &&
                        current_key->validity != GT_TRUST_EXPIRED &&
                        current_key->validity != GT_TRUST_REVOKED) {
                        if (sub->can_encrypt) current_key->usable_encrypt = true;
                        if (sub->can_sign)    current_key->usable_sign    = true;
                    }
                }

                /* Append to key's subkey list */
                if (!current_key->subkeys) {
                    current_key->subkeys = sub;
                } else {
                    gt_subkey_t *s = current_key->subkeys;
                    while (s->next) s = s->next;
                    s->next = sub;
                }
                last_subkey = sub;
            }
        }
    }

    return true;
}
