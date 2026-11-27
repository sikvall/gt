/**
 * @file key.h
 * @brief Data models representing GPG keys, subkeys, user IDs, and trust levels.
 *
 * Provides strongly-typed C representations for GPG public and secret keys,
 * subkeys, signatures, capabilities, and keyrings.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#ifndef GT_MODEL_KEY_H
#define GT_MODEL_KEY_H

#include <stdbool.h>
#include <time.h>

/**
 * @def GT_KEY_MAX_ID_LEN
 * @brief Maximum length of key ID hex string (16 chars + NUL).
 */
#define GT_KEY_MAX_ID_LEN 32

/**
 * @def GT_KEY_MAX_FPR_LEN
 * @brief Maximum length of fingerprint hex string (40 chars + NUL, plus optional spaces).
 */
#define GT_KEY_MAX_FPR_LEN 64

/**
 * @def GT_KEY_MAX_STR_LEN
 * @brief Maximum length for human-readable names and emails.
 */
#define GT_KEY_MAX_STR_LEN 256

/**
 * @brief Key trust and validity levels conforming to GPG trust model.
 */
typedef enum {
    GT_TRUST_UNKNOWN   = 0, /**< Trust not assigned or indeterminate */
    GT_TRUST_UNDEFINED = 1, /**< Owner trust is explicitly undefined */
    GT_TRUST_NEVER     = 2, /**< Do not trust owner to sign other keys */
    GT_TRUST_MARGINAL  = 3, /**< Marginally trusted */
    GT_TRUST_FULL      = 4, /**< Fully trusted */
    GT_TRUST_ULTIMATE  = 5, /**< Ultimately trusted (own keys) */
    GT_TRUST_EXPIRED   = 6, /**< Key has expired */
    GT_TRUST_REVOKED   = 7  /**< Key has been revoked */
} gt_trust_level_t;

/**
 * @brief Key primary type.
 */
typedef enum {
    GT_KEY_TYPE_PUBLIC = 0, /**< Public key (pub) */
    GT_KEY_TYPE_SECRET = 1  /**< Secret / private key (sec) */
} gt_key_type_t;

/**
 * @brief Structure representing a User ID (UID) associated with a key.
 */
typedef struct gt_uid {
    char uid_string[GT_KEY_MAX_STR_LEN]; /**< Full user ID, e.g. "Name (Comment) <email>" */
    char name[GT_KEY_MAX_STR_LEN];       /**< Parsed real name */
    char email[GT_KEY_MAX_STR_LEN];      /**< Parsed email address */
    char comment[GT_KEY_MAX_STR_LEN];    /**< Parsed comment */
    gt_trust_level_t validity;           /**< UID validity level */
    struct gt_uid *next;                 /**< Pointer to next UID in list */
} gt_uid_t;

/**
 * @brief Structure representing a subkey (sub / ssb).
 */
typedef struct gt_subkey {
    char key_id[GT_KEY_MAX_ID_LEN];      /**< 16-character hexadecimal key ID */
    char fingerprint[GT_KEY_MAX_FPR_LEN];/**< 40-character hex fingerprint */
    int algo_id;                         /**< Algorithm identifier (1=RSA, 19=ECDSA, etc.) */
    char algo_name[32];                  /**< Algorithm name, e.g. "RSA", "Ed25519" */
    int key_length;                      /**< Key size in bits (e.g. 2048, 3072, 4096) */
    time_t created_time;                 /**< Creation timestamp */
    time_t expires_time;                 /**< Expiry timestamp (0 if never) */
    bool can_encrypt;                    /**< Capability [E] */
    bool can_sign;                       /**< Capability [S] */
    bool can_certify;                    /**< Capability [C] */
    bool can_authenticate;               /**< Capability [A] */
    bool is_secret;                      /**< True if secret key material is available */
    gt_trust_level_t trust;              /**< Trust / validity */
    struct gt_subkey *next;              /**< Pointer to next subkey */
} gt_subkey_t;

/**
 * @brief Structure representing a primary GPG key.
 */
typedef struct gt_key {
    char key_id[GT_KEY_MAX_ID_LEN];      /**< Primary key ID */
    char fingerprint[GT_KEY_MAX_FPR_LEN];/**< Full primary fingerprint */
    gt_key_type_t key_type;              /**< Public or Secret key */
    int algo_id;                         /**< Algorithm ID */
    char algo_name[32];                  /**< Algorithm name, e.g. "RSA", "Ed25519" */
    int key_length;                      /**< Key length in bits */
    time_t created_time;                 /**< Creation timestamp */
    time_t expires_time;                 /**< Expiry timestamp (0 if no expiry) */
    gt_trust_level_t ownertrust;         /**< Assigned owner trust */
    gt_trust_level_t validity;           /**< Calculated key validity */

    bool can_encrypt;                    /**< Has encryption capability [E] */
    bool can_sign;                       /**< Has signing capability [S] */
    bool can_certify;                    /**< Has certification capability [C] */
    bool can_authenticate;               /**< Has authentication capability [A] */
    bool usable_encrypt;                 /**< True if non-expired/non-revoked key/subkey can encrypt */
    bool usable_sign;                    /**< True if non-expired/non-revoked key/subkey can sign */
    bool is_selected;                    /**< True if marked/selected by user (Ins/Space) */

    gt_uid_t *uids;                      /**< Linked list of user IDs */
    gt_subkey_t *subkeys;                /**< Linked list of subkeys */

    struct gt_key *next;                 /**< Pointer to next key in keyring list */
} gt_key_t;

/**
 * @brief Container tracking a collection of keys.
 */
typedef struct {
    gt_key_t *head;                      /**< Head pointer of linked key list */
    int count;                           /**< Total number of keys in collection */
} gt_keyring_t;

/**
 * @brief Allocate and initialize an empty key structure.
 *
 * @param[in] type Key type (public or secret).
 * @return Pointer to freshly allocated key, or NULL on error.
 */
gt_key_t *gt_key_new(gt_key_type_t type);

/**
 * @brief Free a single key and all associated UIDs and subkeys.
 *
 * @param[in,out] key Pointer to key to free.
 */
void gt_key_free(gt_key_t *key);

/**
 * @brief Initialize an empty keyring container.
 *
 * @param[out] keyring Pointer to keyring to initialize.
 */
void gt_keyring_init(gt_keyring_t *keyring);

/**
 * @brief Free all keys within a keyring container.
 *
 * @param[in,out] keyring Pointer to keyring container to clear.
 */
void gt_keyring_free(gt_keyring_t *keyring);

/**
 * @brief Append a key to the end of a keyring list.
 *
 * @param[in,out] keyring Target keyring.
 * @param[in] key Key to append.
 */
void gt_keyring_add(gt_keyring_t *keyring, gt_key_t *key);

/**
 * @brief Find a key by its fingerprint or key ID.
 *
 * @param[in] keyring Keyring to search.
 * @param[in] query Fingerprint or Key ID string (case-insensitive).
 * @return Matching key pointer, or NULL if not found.
 */
gt_key_t *gt_keyring_find(const gt_keyring_t *keyring, const char *query);

/**
 * @brief Convert a trust level enum to a human-readable label.
 *
 * @param[in] trust Trust enum.
 * @return Static display string, e.g. "Ultimate", "Full", "Marginal", "Never".
 */
const char *gt_trust_to_string(gt_trust_level_t trust);

/**
 * @brief Convert trust level string or colon code to enum.
 *
 * @param[in] code GPG colon code ('u', 'f', 'm', 'n', 'q', 'e', 'r') or integer string.
 * @return Parsed trust level enum.
 */
gt_trust_level_t gt_trust_from_code(char code);

/**
 * @brief Count how many keys in the keyring are currently marked/selected.
 *
 * @param[in] keyring Keyring to inspect.
 * @return Number of keys with is_selected == true.
 */
int gt_keyring_selected_count(const gt_keyring_t *keyring);

/**
 * @brief Mark or unmark all keys in a keyring.
 *
 * @param[in,out] keyring Target keyring.
 * @param[in] selected Selection state to apply to every key.
 */
void gt_keyring_set_all_selected(gt_keyring_t *keyring, bool selected);

/**
 * @brief Invert the is_selected state on every key in a keyring.
 *
 * @param[in,out] keyring Target keyring.
 */
void gt_keyring_invert_selection(gt_keyring_t *keyring);

#endif /* GT_MODEL_KEY_H */
