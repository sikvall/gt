/**
 * @file key.c
 * @brief Implementation of key models and container management.
 *
 * Implements allocation, deallocation, searches, and string formatting
 * for keys, user IDs, subkeys, and keyrings.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "model/key.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>

gt_key_t *gt_key_new(gt_key_type_t type)
{
    gt_key_t *key = (gt_key_t *)calloc(1, sizeof(gt_key_t));
    if (!key) {
        return NULL;
    }
    key->key_type = type;
    key->ownertrust = GT_TRUST_UNKNOWN;
    key->validity = GT_TRUST_UNKNOWN;
    return key;
}

void gt_key_free(gt_key_t *key)
{
    if (!key) {
        return;
    }

    /* Free linked list of UIDs */
    gt_uid_t *uid = key->uids;
    while (uid) {
        gt_uid_t *next = uid->next;
        free(uid);
        uid = next;
    }

    /* Free linked list of subkeys */
    gt_subkey_t *sub = key->subkeys;
    while (sub) {
        gt_subkey_t *next = sub->next;
        free(sub);
        sub = next;
    }

    free(key);
}

void gt_keyring_init(gt_keyring_t *keyring)
{
    if (!keyring) {
        return;
    }
    keyring->head = NULL;
    keyring->count = 0;
}

void gt_keyring_free(gt_keyring_t *keyring)
{
    if (!keyring) {
        return;
    }

    gt_key_t *curr = keyring->head;
    while (curr) {
        gt_key_t *next = curr->next;
        gt_key_free(curr);
        curr = next;
    }

    keyring->head = NULL;
    keyring->count = 0;
}

void gt_keyring_add(gt_keyring_t *keyring, gt_key_t *key)
{
    if (!keyring || !key) {
        return;
    }

    key->next = NULL;

    if (!keyring->head) {
        keyring->head = key;
    } else {
        gt_key_t *tail = keyring->head;
        while (tail->next) {
            tail = tail->next;
        }
        tail->next = key;
    }

    keyring->count++;
}

gt_key_t *gt_keyring_find(const gt_keyring_t *keyring, const char *query)
{
    if (!keyring || !query || query[0] == '\0') {
        return NULL;
    }

    for (gt_key_t *k = keyring->head; k; k = k->next) {
        /* Check primary key ID */
        if (strcasecmp(k->key_id, query) == 0) {
            return k;
        }

        /* Check primary fingerprint */
        if (strcasecmp(k->fingerprint, query) == 0) {
            return k;
        }

        /* Check subkey IDs and fingerprints */
        for (gt_subkey_t *s = k->subkeys; s; s = s->next) {
            if (strcasecmp(s->key_id, query) == 0 ||
                strcasecmp(s->fingerprint, query) == 0) {
                return k;
            }
        }
    }

    return NULL;
}

int gt_keyring_selected_count(const gt_keyring_t *keyring)
{
    if (!keyring) {
        return 0;
    }

    int selected = 0;
    for (const gt_key_t *k = keyring->head; k; k = k->next) {
        if (k->is_selected) {
            selected++;
        }
    }
    return selected;
}

void gt_keyring_set_all_selected(gt_keyring_t *keyring, bool selected)
{
    if (!keyring) {
        return;
    }

    for (gt_key_t *k = keyring->head; k; k = k->next) {
        k->is_selected = selected;
    }
}

void gt_keyring_invert_selection(gt_keyring_t *keyring)
{
    if (!keyring) {
        return;
    }

    for (gt_key_t *k = keyring->head; k; k = k->next) {
        k->is_selected = !k->is_selected;
    }
}

const char *gt_trust_to_string(gt_trust_level_t trust)
{
    switch (trust) {
        case GT_TRUST_ULTIMATE:  return "Ultimate";
        case GT_TRUST_FULL:      return "Full";
        case GT_TRUST_MARGINAL:  return "Marginal";
        case GT_TRUST_NEVER:     return "Never";
        case GT_TRUST_UNDEFINED: return "Undefined";
        case GT_TRUST_EXPIRED:   return "Expired";
        case GT_TRUST_REVOKED:   return "Revoked";
        case GT_TRUST_UNKNOWN:
        default:
            return "Unknown";
    }
}

gt_trust_level_t gt_trust_from_code(char code)
{
    switch (code) {
        case 'u':
        case '5':
            return GT_TRUST_ULTIMATE;
        case 'f':
        case '4':
            return GT_TRUST_FULL;
        case 'm':
        case '3':
            return GT_TRUST_MARGINAL;
        case 'n':
        case '2':
            return GT_TRUST_NEVER;
        case 'q':
        case '1':
            return GT_TRUST_UNDEFINED;
        case 'e':
            return GT_TRUST_EXPIRED;
        case 'r':
            return GT_TRUST_REVOKED;
        case 'o':
        case '-':
        default:
            return GT_TRUST_UNKNOWN;
    }
}
