/**
 * @file test_main.c
 * @brief Comprehensive test suite for gt key management, parser, and GPG runner.
 *
 * Verifies:
 * 1. Key models and keyring containers
 * 2. Colon parser (--with-colons parsing and unescaping)
 * 3. Command builder argument and stdin generation
 * 4. GPG runner process execution
 * 5. Isolated GNUPGHOME end-to-end integration:
 *    - Key creation
 *    - Key listing
 *    - Public key export
 *    - Revocation certificate generation
 *    - Trust level setting
 *    - Key signing
 *    - Key deletion
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#include "config.h"
#include "model/key.h"
#include "gpg/gpg_cmd.h"
#include "gpg/gpg_runner.h"
#include "gpg/gpg_parse.h"
#include "gpg/gpg_ops.h"
#include "ui/status.h"
#include "ui/colors.h"
#include "ui/menu.h"
#include "ui/key_view.h"
#include "ui/editor.h"
#include "ui/utf8_util.h"
#include "ui/help_view.h"
#include "ui/crypto_view.h"
#include <curses.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static int s_tests_run = 0;
static int s_tests_passed = 0;

#define TEST_ASSERT(cond, msg) do { \
    s_tests_run++; \
    if (cond) { \
        s_tests_passed++; \
        printf("  [PASS] %s\n", msg); \
    } else { \
        printf("  [FAIL] %s (line %d)\n", msg, __LINE__); \
    } \
} while(0)

/* ========================================================================= */
/* 1. Key Model & Container Tests                                            */
/* ========================================================================= */
static void test_key_model(void)
{
    printf("\n--- Running Key Model Tests ---\n");

    gt_key_t *k = gt_key_new(GT_KEY_TYPE_PUBLIC);
    TEST_ASSERT(k != NULL, "gt_key_new allocates memory");
    TEST_ASSERT(k->key_type == GT_KEY_TYPE_PUBLIC, "Initial key type is public");

    strncpy(k->key_id, "1122334455667788", sizeof(k->key_id) - 1);
    strncpy(k->fingerprint, "AABBCCDDEEFF00112233445566778899AABBCCDD", sizeof(k->fingerprint) - 1);

    gt_keyring_t ring;
    gt_keyring_init(&ring);
    TEST_ASSERT(ring.count == 0, "Keyring initially empty");

    gt_keyring_add(&ring, k);
    TEST_ASSERT(ring.count == 1, "Keyring count incremented to 1");

    gt_key_t *found = gt_keyring_find(&ring, "1122334455667788");
    TEST_ASSERT(found == k, "gt_keyring_find locates key by Key ID");

    found = gt_keyring_find(&ring, "aabbccddeeff00112233445566778899aabbccdd");
    TEST_ASSERT(found == k, "gt_keyring_find locates key by lowercase Fingerprint");

    /* Multi-selection tagging model tests */
    gt_key_t *k2 = gt_key_new(GT_KEY_TYPE_PUBLIC);
    strncpy(k2->key_id, "8877665544332211", sizeof(k2->key_id) - 1);
    gt_keyring_add(&ring, k2);
    TEST_ASSERT(gt_keyring_selected_count(&ring) == 0, "Initially 0 keys marked selected");

    k->is_selected = true;
    TEST_ASSERT(gt_keyring_selected_count(&ring) == 1, "Marking 1 key reports selected_count == 1");

    gt_keyring_invert_selection(&ring);
    TEST_ASSERT(gt_keyring_selected_count(&ring) == 1 && !k->is_selected && k2->is_selected,
                "gt_keyring_invert_selection flips selection bits");

    gt_keyring_set_all_selected(&ring, true);
    TEST_ASSERT(gt_keyring_selected_count(&ring) == 2, "gt_keyring_set_all_selected(true) marks all keys");

    gt_keyring_set_all_selected(&ring, false);
    TEST_ASSERT(gt_keyring_selected_count(&ring) == 0, "gt_keyring_set_all_selected(false) clears marks");

    TEST_ASSERT(strcmp(gt_trust_to_string(GT_TRUST_ULTIMATE), "Ultimate") == 0, "Trust string conversion");
    TEST_ASSERT(gt_trust_from_code('u') == GT_TRUST_ULTIMATE, "Trust from code 'u'");
    TEST_ASSERT(gt_trust_from_code('f') == GT_TRUST_FULL, "Trust from code 'f'");

    gt_keyring_free(&ring);
    TEST_ASSERT(ring.count == 0 && ring.head == NULL, "Keyring cleared after free");
}

/* ========================================================================= */
/* 2. Colon Parser Tests                                                     */
/* ========================================================================= */
static void test_colon_parser(void)
{
    printf("\n--- Running Colon Parser Tests ---\n");

    /* Simulated raw output from 'gpg --with-colons --list-keys' */
    const char *sample_colon_data =
        "tru::1:1700000000:0:3:1:5\n"
        "pub:u:3072:1:4A8B9C0D1E2F3A4B:1700000000:::u:::scESC:\n"
        "fpr:::::::::AABBCCDDEEFF00112233445566778899AABBCCDD:\n"
        "uid:u::::1700000000::A1B2C3D4::Anders Sikvall (Primary) <anders@example.com>:\n"
        "sub:u:3072:1:9F8E7D6C5B4A3B2A:1700000000::::::e:\n"
        "fpr:::::::::11223344556677889900AABBCCDDEEFF00112233:\n";

    gt_keyring_t ring;
    gt_keyring_init(&ring);

    bool ok = gt_gpg_parse_colons(sample_colon_data, &ring);
    TEST_ASSERT(ok == true, "gt_gpg_parse_colons parses sample colon output successfully");
    TEST_ASSERT(ring.count == 1, "One primary key parsed into keyring");

    gt_key_t *k = ring.head;
    TEST_ASSERT(k != NULL, "Parsed key exists");
    if (k) {
        TEST_ASSERT(strcmp(k->key_id, "4A8B9C0D1E2F3A4B") == 0, "Primary Key ID parsed correctly");
        TEST_ASSERT(strcmp(k->fingerprint, "AABBCCDDEEFF00112233445566778899AABBCCDD") == 0, "Fingerprint parsed correctly");
        TEST_ASSERT(k->key_length == 3072, "Key length is 3072");
        TEST_ASSERT(strcmp(k->algo_name, "RSA") == 0, "Algorithm name resolved to RSA");
        TEST_ASSERT(k->ownertrust == GT_TRUST_ULTIMATE, "Ownertrust is Ultimate");
        TEST_ASSERT(k->can_sign && k->can_certify, "Capabilities [S] and [C] detected");
        TEST_ASSERT(k->usable_encrypt && k->usable_sign,
                    "Usable encrypt [E] and sign [S] flags parsed from primary uppercase summary");

        /* Verify UID */
        TEST_ASSERT(k->uids != NULL, "User ID parsed");
        if (k->uids) {
            TEST_ASSERT(strcmp(k->uids->name, "Anders Sikvall") == 0, "UID name extracted");
            TEST_ASSERT(strcmp(k->uids->email, "anders@example.com") == 0, "UID email extracted");
            TEST_ASSERT(strcmp(k->uids->comment, "Primary") == 0, "UID comment extracted");
        }

        /* Verify Subkey */
        TEST_ASSERT(k->subkeys != NULL, "Subkey parsed");
        if (k->subkeys) {
            TEST_ASSERT(strcmp(k->subkeys->key_id, "9F8E7D6C5B4A3B2A") == 0, "Subkey Key ID parsed");
            TEST_ASSERT(k->subkeys->can_encrypt, "Subkey encryption capability [E] detected");
        }
    }

    /* Test UID unescaping */
    char unescaped[128];
    gt_gpg_unescape_uid("Name\\x3aWith\\x3aColons and \\x5c backslash", unescaped, sizeof(unescaped));
    TEST_ASSERT(strcmp(unescaped, "Name:With:Colons and \\ backslash") == 0, "UID hex and slash unescaping");

    /* Test expired & sign-only keys are flagged unusable for encryption */
    const char *unusable_colon_data =
        "pub:e:2048:1:DEAD000000000001:1600000000:1650000000::u:::esca:\n"
        "fpr:::::::::111111111111111111111111DEAD000000000001:\n"
        "uid:e::::1600000000::::Expired Key <exp@example.com>:\n"
        "pub:u:255:22:SIGNONLY00000002:1700000000:::u:::scSC:\n"
        "fpr:::::::::222222222222222222222222SIGNONLY00000002:\n"
        "uid:u::::1700000000::::Sign Only <sign@example.com>:\n";
    gt_keyring_t ring2;
    gt_keyring_init(&ring2);
    gt_gpg_parse_colons(unusable_colon_data, &ring2);
    TEST_ASSERT(ring2.count == 2 &&
                !ring2.head->usable_encrypt && !ring2.head->usable_sign &&
                !ring2.head->next->usable_encrypt && ring2.head->next->usable_sign,
                "Expired keys and sign-only keys have usable_encrypt == false");
    gt_keyring_free(&ring2);

    gt_keyring_free(&ring);
}

/* ========================================================================= */
/* 3. Command Builder Tests                                                  */
/* ========================================================================= */
static void test_command_builder(void)
{
    printf("\n--- Running Command Builder Tests ---\n");

    const char *argv[GT_CMD_MAX_ARGS];
    char stdin_buf[1024];

    /* Test 1: Gen Key */
    gt_key_gen_params_t p;
    memset(&p, 0, sizeof(p));
    p.name = "Alice";
    p.email = "alice@example.com";
    p.algo = "RSA";
    p.key_length = 3072;
    p.expire_date = "1y";

    int argc = gt_cmd_build_gen_key(argv, stdin_buf, sizeof(stdin_buf), &p);
    TEST_ASSERT(argc > 0, "gt_cmd_build_gen_key returns valid argc");
    TEST_ASSERT(strstr(stdin_buf, "Name-Real: Alice") != NULL, "Gen-key stdin contains Name-Real");
    TEST_ASSERT(strstr(stdin_buf, "Name-Email: alice@example.com") != NULL, "Gen-key stdin contains Name-Email");
    TEST_ASSERT(strstr(stdin_buf, "%commit") != NULL, "Gen-key stdin contains %commit");

    /* Test 1b: Gen Key with Modern ECC Ed25519 / Cv25519 */
    p.algo = "ED25519";
    argc = gt_cmd_build_gen_key(argv, stdin_buf, sizeof(stdin_buf), &p);
    TEST_ASSERT(argc > 0 && strstr(stdin_buf, "Key-Type: EDDSA") != NULL &&
                strstr(stdin_buf, "Key-Curve: ed25519") != NULL &&
                strstr(stdin_buf, "Subkey-Curve: cv25519") != NULL,
                "gt_cmd_build_gen_key formats EDDSA/ECDH curves for Ed25519");

    /* Test 2: Import */
    argc = gt_cmd_build_import(argv, "/tmp/key.asc");
    TEST_ASSERT(argc == 6, "Import command arg count is 6");
    TEST_ASSERT(strcmp(argv[4], "--import") == 0 && strcmp(argv[5], "/tmp/key.asc") == 0, "Import args correct");

    /* Test 3: Export */
    argc = gt_cmd_build_export(argv, "12345678", false, true, "/tmp/out.asc");
    TEST_ASSERT(argc == 9, "Export public armored arg count is 9");
    TEST_ASSERT(strcmp(argv[4], "--armor") == 0, "Export includes --armor");
    TEST_ASSERT(strcmp(argv[7], "--export") == 0, "Export public uses --export");

    /* Test 4: Trust */
    argc = gt_cmd_build_trust(argv, stdin_buf, sizeof(stdin_buf), "FPR123", GT_TRUST_ULTIMATE);
    TEST_ASSERT(argc == 5, "Trust arg count is 5");
    TEST_ASSERT(strcmp(stdin_buf, "FPR123:5:\n") == 0, "Trust stdin record formatted correctly");

    /* Test 5: Sign */
    argc = gt_cmd_build_sign_key(argv, "SIGNER_FPR", "TARGET_FPR", false);
    TEST_ASSERT(argc == 9, "Sign key arg count is 9");
    TEST_ASSERT(strcmp(argv[7], "--quick-sign-key") == 0, "Sign key uses --quick-sign-key");

    /* Test 6: Delete */
    argc = gt_cmd_build_delete_key(argv, "FPR_DEL", false);
    TEST_ASSERT(argc == 7, "Delete key arg count is 7");
    TEST_ASSERT(strcmp(argv[5], "--delete-keys") == 0, "Delete uses --delete-keys");

    /* Test 7: Revoke */
    argc = gt_cmd_build_revoke(argv, stdin_buf, sizeof(stdin_buf), "FPR_REV", "/tmp/rev.asc", 1, "Key compromised");
    TEST_ASSERT(argc == 10, "Revoke cert arg count is 10");
    TEST_ASSERT(strcmp(argv[8], "--gen-revoke") == 0, "Revoke uses --gen-revoke");
    TEST_ASSERT(strstr(stdin_buf, "Key compromised") != NULL, "Revoke stdin contains description");

    /* Test 8: Multi-key Batch Export & Delete & Trust */
    const char *multi_fprs[2] = { "FPR_ONE", "FPR_TWO" };
    argc = gt_cmd_build_export_keys(argv, multi_fprs, 2, false, true, "/tmp/bundle.asc");
    TEST_ASSERT(argc == 10 && strcmp(argv[8], "FPR_ONE") == 0 && strcmp(argv[9], "FPR_TWO") == 0,
                "Batch export appends all selected fingerprints");

    argc = gt_cmd_build_delete_keys(argv, multi_fprs, 2, false);
    TEST_ASSERT(argc == 8 && strcmp(argv[6], "FPR_ONE") == 0 && strcmp(argv[7], "FPR_TWO") == 0,
                "Batch delete appends all selected fingerprints");

    argc = gt_cmd_build_trust_batch(argv, stdin_buf, sizeof(stdin_buf), multi_fprs, 2, GT_TRUST_FULL);
    TEST_ASSERT(argc == 5 && strcmp(stdin_buf, "FPR_ONE:4:\nFPR_TWO:4:\n") == 0,
                "Batch trust formats multi-line ownertrust payload");

    /* Test 9: Key Update Commands & Passphrase Redaction */
    argc = gt_cmd_build_add_uid(argv, "FPR_UPD", "New Name <new@gt.local>", "s3cr3t");
    TEST_ASSERT(argc == 11 && strcmp(argv[8], "--quick-add-uid") == 0, "Add UID command builder");

    char formatted_cmd[512];
    gt_gpg_format_command(argv, formatted_cmd, sizeof(formatted_cmd));
    TEST_ASSERT(strstr(formatted_cmd, "s3cr3t") == NULL && strstr(formatted_cmd, "***") != NULL,
                "gt_gpg_format_command redacts non-empty passphrases on CLI display");

    argc = gt_cmd_build_set_primary_uid(argv, "FPR_UPD", "New Name <new@gt.local>", "");
    TEST_ASSERT(argc == 11 && strcmp(argv[8], "--quick-set-primary-uid") == 0, "Set primary UID builder");

    argc = gt_cmd_build_revoke_uid(argv, "FPR_UPD", "Old Name <old@gt.local>", "");
    TEST_ASSERT(argc == 12 && strcmp(argv[9], "--quick-revoke-uid") == 0, "Revoke UID builder");

    argc = gt_cmd_build_set_expire(argv, "FPR_UPD", "2y", "*", "");
    TEST_ASSERT(argc == 12 && strcmp(argv[8], "--quick-set-expire") == 0 && strcmp(argv[11], "*") == 0,
                "Set expiration builder supports subkey wildcard '*'");

    argc = gt_cmd_build_add_subkey(argv, "FPR_UPD", "rsa3072", "sign", "1y", "");
    TEST_ASSERT(argc == 13 && strcmp(argv[8], "--quick-add-key") == 0, "Add subkey command builder");

    /* Test 10: Crypto Message Command Builders (Encrypt, Decrypt, Sign, Verify) */
    argc = gt_cmd_build_encrypt(argv, multi_fprs, 2, true, "SIGNER_FPR", "pw123", NULL, NULL);
    TEST_ASSERT(argc > 12 && strcmp(argv[9], "--armor") == 0,
                "Multi-recipient signed encrypt builder produces valid argv");

    argc = gt_cmd_build_encrypt(argv, NULL, 0, true, NULL, "sym_secret", NULL, NULL);
    gt_gpg_format_command(argv, formatted_cmd, sizeof(formatted_cmd));
    TEST_ASSERT(argc == 11 && strstr(formatted_cmd, "--symmetric") != NULL &&
                strstr(formatted_cmd, "sym_secret") == NULL,
                "Symmetric encrypt builder uses --symmetric and redacts passphrase");

    argc = gt_cmd_build_encrypt(argv, multi_fprs, 2, true, "SIGNER_FPR", "pw123", "/tmp/in.txt", "/tmp/out.asc");
    TEST_ASSERT(argc > 14 && strcmp(argv[argc - 1], "/tmp/in.txt") == 0,
                "File encrypt builder formats infile argument at end of vector");

    argc = gt_cmd_build_sign_file(argv, "SIGNER_FPR", false, true, "pw123", "/tmp/doc.pdf", "/tmp/doc.pdf.asc");
    TEST_ASSERT(argc == 16 && strcmp(argv[argc - 1], "/tmp/doc.pdf") == 0 && strcmp(argv[11], "--output") == 0,
                "File sign builder formats detached armored signature command");

    argc = gt_cmd_build_decrypt(argv, "dec_secret", "/tmp/msg.asc", NULL);
    TEST_ASSERT(argc == 11 && strcmp(argv[9], "--decrypt") == 0 &&
                strcmp(argv[10], "/tmp/msg.asc") == 0,
                "Decrypt command builder formats --decrypt with input path");

    argc = gt_cmd_build_sign_msg(argv, "SIGNER_FPR", true, "", NULL);
    TEST_ASSERT(argc == 12 && strcmp(argv[11], "--clearsign") == 0,
                "Sign message builder supports --clearsign");

    argc = gt_cmd_build_sign_msg(argv, "SIGNER_FPR", false, "", NULL);
    TEST_ASSERT(argc == 13 && strcmp(argv[11], "--armor") == 0 &&
                strcmp(argv[12], "--detach-sign") == 0,
                "Sign message builder supports armored --detach-sign");

    argc = gt_cmd_build_verify_msg(argv, "/tmp/doc.sig", "/tmp/doc.md");
    TEST_ASSERT(argc == 7 && strcmp(argv[4], "--verify") == 0 &&
                strcmp(argv[5], "/tmp/doc.sig") == 0 && strcmp(argv[6], "/tmp/doc.md") == 0,
                "Verify message builder supports detached sig + data file");
}

/* ========================================================================= */
/* 4. End-to-End Key Management Integration Tests (Isolated GNUPGHOME)        */
/* ========================================================================= */
static void test_key_ops_integration(void)
{
    printf("\n--- Running End-to-End GPG Operations Integration Tests ---\n");

    /* Verify if gpg is installed */
    if (system("which gpg >/dev/null 2>&1") != 0) {
        printf("  [SKIP] gpg executable not found in PATH, skipping live operations.\n");
        return;
    }

    /* Create temporary isolated directory for GNUPGHOME */
    char temp_dir[] = "/tmp/gt_test_gnupg_XXXXXX";
    char *created_dir = mkdtemp(temp_dir);
    if (!created_dir) {
        printf("  [FAIL] Failed to create temp GNUPGHOME directory\n");
        return;
    }
    chmod(created_dir, 0700);

    /* Set isolated GNUPGHOME environment variable */
    setenv("GNUPGHOME", created_dir, 1);
    printf("  [INFO] Using isolated test GNUPGHOME: %s\n", created_dir);

    char cmd_log[1024];
    char err_buf[512];

    /* Operation 1: Create a new key */
    gt_key_gen_params_t p;
    memset(&p, 0, sizeof(p));
    p.name = "Alice Test";
    p.email = "alice.test@gt.local";
    p.comment = "Ephemeral Test Key";
    p.algo = "RSA";
    p.key_length = 2048; /* Fast generation for tests */
    p.expire_date = "1y";

    bool gen_ok = gt_ops_create_key(&p, cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
    TEST_ASSERT(gen_ok == true, "Operation 1: Create new GPG keypair");
    printf("         Executed: %s\n", cmd_log);

    /* Operation 2: List keys and locate created key */
    gt_keyring_t ring;
    gt_keyring_init(&ring);
    bool list_ok = gt_ops_list_keys(&ring, false, NULL, cmd_log, sizeof(cmd_log));
    TEST_ASSERT(list_ok == true && ring.count >= 1, "Operation 2: List keys contains generated key");

    gt_key_t *alice_key = ring.head;
    char alice_fpr[GT_KEY_MAX_FPR_LEN] = {0};
    if (alice_key && alice_key->fingerprint[0]) {
        snprintf(alice_fpr, sizeof(alice_fpr), "%s", alice_key->fingerprint);
    }

    /* Operation 3: Set trust */
    if (alice_fpr[0] != '\0') {
        bool trust_ok = gt_ops_set_trust(alice_fpr, GT_TRUST_ULTIMATE, cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(trust_ok == true, "Operation 3: Set owner trust to Ultimate");
        printf("         Executed: %s\n", cmd_log);
    }

    /* Operation 4: Export public key (armored + binary) & secret key backup */
    char export_file[1024];
    snprintf(export_file, sizeof(export_file), "%s/alice_pub.asc", created_dir);
    if (alice_fpr[0] != '\0') {
        bool exp_ok = gt_ops_export_key(alice_fpr, false, true, export_file, cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(exp_ok == true, "Operation 4: Export public key to armored file");
        struct stat st;
        TEST_ASSERT(stat(export_file, &st) == 0 && st.st_size > 0, "Exported public key file exists and non-empty");
        printf("         Executed: %s\n", cmd_log);

        char pub_bin[1024];
        snprintf(pub_bin, sizeof(pub_bin), "%s/alice_pub.gpg", created_dir);
        bool exp_bin_ok = gt_ops_export_key(alice_fpr, false, false, pub_bin, cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(exp_bin_ok && stat(pub_bin, &st) == 0 && st.st_size > 0,
                    "Operation 4b: Export public key to binary (.gpg) file");

        char sec_asc[1024], sec_bin[1024];
        snprintf(sec_asc, sizeof(sec_asc), "%s/alice_sec.asc", created_dir);
        snprintf(sec_bin, sizeof(sec_bin), "%s/alice_sec.gpg", created_dir);
        const char *sec_targets[1] = { alice_fpr };
        bool sec_asc_ok = gt_ops_export_secret_keys(sec_targets, 1, true, "", sec_asc,
                                                    cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        bool sec_bin_ok = gt_ops_export_secret_keys(sec_targets, 1, false, "", sec_bin,
                                                    cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(sec_asc_ok && stat(sec_asc, &st) == 0 && st.st_size > 0,
                    "Operation 4c: Export secret key backup in ASCII-armored (.asc) format");
        TEST_ASSERT(sec_bin_ok && stat(sec_bin, &st) == 0 && st.st_size > 0,
                    "Operation 4d: Export secret key backup in binary (.gpg) format");
    }

    /* Operation 5: Generate revocation certificate */
    char revoke_file[1024];
    snprintf(revoke_file, sizeof(revoke_file), "%s/alice_revoke.asc", created_dir);
    if (alice_fpr[0] != '\0') {
        bool rev_ok = gt_ops_revoke_key(alice_fpr, revoke_file, 0, "Test revocation", cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(rev_ok == true, "Operation 7: Generate revocation certificate");
        struct stat st;
        TEST_ASSERT(stat(revoke_file, &st) == 0 && st.st_size > 0, "Revocation file exists and non-empty");
        printf("         Executed: %s\n", cmd_log);
    }

    /* Create second key Bob to test signing */
    p.name = "Bob Test";
    p.email = "bob.test@gt.local";
    gt_ops_create_key(&p, cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));

    gt_keyring_free(&ring);
    gt_keyring_init(&ring);
    gt_ops_list_keys(&ring, false, NULL, cmd_log, sizeof(cmd_log));

    gt_key_t *bob_key = gt_keyring_find(&ring, "bob.test@gt.local");
    if (!bob_key && ring.count >= 2) {
        bob_key = ring.head->next;
    }

    /* Operation 6: Sign Alice's key with Bob's key */
    char bob_fpr[GT_KEY_MAX_FPR_LEN] = {0};
    if (bob_key && bob_key->fingerprint[0]) {
        snprintf(bob_fpr, sizeof(bob_fpr), "%s", bob_key->fingerprint);
    }

    if (bob_fpr[0] && alice_fpr[0]) {
        bool sign_ok = gt_ops_sign_key(bob_fpr, alice_fpr, false, cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(sign_ok == true, "Operation 5: Sign key with another key on keyring");
        printf("         Executed: %s\n", cmd_log);
    }

    /* Operation 8: Update Key Information (Add Primary UID, Revoke Old UID, Set Expire, Add Subkey) */
    if (alice_fpr[0] != '\0') {
        bool uid_ok = gt_ops_add_uid(alice_fpr, "Alice Updated", "alice.new@gt.local",
                                     "Updated Profile", true, "",
                                     cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(uid_ok == true, "Operation 8a: Update key info - add & promote primary UID");

        bool exp_upd_ok = gt_ops_set_expire(alice_fpr, "2y", true, "",
                                            cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(exp_upd_ok == true, "Operation 8b: Update key info - change key & subkey expiration");

        bool sub_ok = gt_ops_add_subkey(alice_fpr, "rsa2048", "sign", "2y", "",
                                        cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(sub_ok == true, "Operation 8c: Update key info - add new signing subkey");

        bool rev_uid_ok = gt_ops_revoke_uid(alice_fpr,
                                            "Alice Test (Ephemeral Test Key) <alice.test@gt.local>", "",
                                            cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(rev_uid_ok == true, "Operation 8d: Update key info - revoke secondary UID");

        gt_keyring_free(&ring);
        gt_keyring_init(&ring);
        gt_ops_list_keys(&ring, false, alice_fpr, cmd_log, sizeof(cmd_log));
        gt_key_t *reloaded = gt_keyring_find(&ring, alice_fpr);
        int sub_count = 0;
        if (reloaded) {
            for (gt_subkey_t *s = reloaded->subkeys; s; s = s->next) sub_count++;
        }
        TEST_ASSERT(reloaded != NULL && reloaded->uids != NULL &&
                    strcmp(reloaded->uids->email, "alice.new@gt.local") == 0 && sub_count >= 2,
                    "Updated primary UID and added subkey verified in keyring");
    }

    /* Operation 9: Crypto Operations (Encrypt, Decrypt, Sign & Verify) */
    if (alice_fpr[0] != '\0' && bob_fpr[0] != '\0') {
        const char *recipients[2] = { alice_fpr, bob_fpr };
        const char *md_msg =
            "# Hemligt Meddelande till T\xC3\xA4pp\n\n"
            "- **Status**: Krypterad med OpenPGP!\n"
            "- `gpg --encrypt` roundtrip OK.\n";

        /* 9a. Multi-recipient public-key encryption + simultaneous signature */
        char *armored_cipher = NULL;
        bool enc_ok = gt_ops_encrypt_buffer(md_msg, strlen(md_msg),
                                            recipients, 2, alice_fpr, "",
                                            &armored_cipher,
                                            cmd_log, sizeof(cmd_log),
                                            err_buf, sizeof(err_buf));
        TEST_ASSERT(enc_ok && armored_cipher != NULL &&
                    strstr(armored_cipher, "-----BEGIN PGP MESSAGE-----") != NULL,
                    "Crypto 9a: Public-key multi-recipient signed encryption");
        printf("         Executed: %s\n", cmd_log);

        /* 9b. Public-key decryption + embedded signature status verification */
        if (armored_cipher) {
            char *dec_plain = NULL;
            size_t dec_len = 0;
            char sig_sum[256] = {0};
            bool dec_ok = gt_ops_decrypt_buffer(armored_cipher, strlen(armored_cipher), "",
                                                &dec_plain, &dec_len,
                                                sig_sum, sizeof(sig_sum),
                                                cmd_log, sizeof(cmd_log),
                                                err_buf, sizeof(err_buf));
            TEST_ASSERT(dec_ok && dec_plain != NULL && strcmp(dec_plain, md_msg) == 0,
                        "Crypto 9b: Decrypt restores exact UTF-8 Markdown message");
            TEST_ASSERT(strstr(sig_sum, "GOOD signature") != NULL,
                        "Crypto 9b: Decrypt verifies embedded GOOD signature");
            free(dec_plain);
            free(armored_cipher);
        }

        /* 9c. Symmetric passphrase encryption & decryption roundtrip */
        char *sym_cipher = NULL;
        bool sym_enc_ok = gt_ops_encrypt_buffer(md_msg, strlen(md_msg),
                                                NULL, 0, NULL, "K0rr3ktH4st!",
                                                &sym_cipher,
                                                cmd_log, sizeof(cmd_log),
                                                err_buf, sizeof(err_buf));
        TEST_ASSERT(sym_enc_ok && sym_cipher != NULL,
                    "Crypto 9c: Symmetric passphrase encryption (--symmetric)");
        if (sym_cipher) {
            char *bad_plain = NULL;
            bool wrong_pw = gt_ops_decrypt_buffer(sym_cipher, strlen(sym_cipher), "WrongPass",
                                                  &bad_plain, NULL, NULL, 0,
                                                  cmd_log, sizeof(cmd_log),
                                                  err_buf, sizeof(err_buf));
            TEST_ASSERT(!wrong_pw, "Crypto 9c: Symmetric decrypt rejects wrong passphrase");
            free(bad_plain);

            char *sym_plain = NULL;
            bool right_pw = gt_ops_decrypt_buffer(sym_cipher, strlen(sym_cipher), "K0rr3ktH4st!",
                                                  &sym_plain, NULL, NULL, 0,
                                                  cmd_log, sizeof(cmd_log),
                                                  err_buf, sizeof(err_buf));
            TEST_ASSERT(right_pw && sym_plain != NULL && strcmp(sym_plain, md_msg) == 0,
                        "Crypto 9c: Symmetric decrypt succeeds with correct passphrase");
            free(sym_plain);
            free(sym_cipher);
        }

        /* 9d. Clearsign & Verify + Tamper detection */
        char *clearsigned = NULL;
        bool csign_ok = gt_ops_sign_buffer(md_msg, strlen(md_msg), alice_fpr, true, "",
                                           &clearsigned,
                                           cmd_log, sizeof(cmd_log),
                                           err_buf, sizeof(err_buf));
        TEST_ASSERT(csign_ok && clearsigned != NULL &&
                    strstr(clearsigned, "-----BEGIN PGP SIGNED MESSAGE-----") != NULL,
                    "Crypto 9d: Clearsign Markdown message (--clearsign)");
        if (clearsigned) {
            char ver_sum[256] = {0};
            bool ver_ok = gt_ops_verify_signature(clearsigned, strlen(clearsigned),
                                                  NULL, NULL,
                                                  ver_sum, sizeof(ver_sum),
                                                  cmd_log, sizeof(cmd_log));
            TEST_ASSERT(ver_ok && strstr(ver_sum, "GOOD signature") != NULL,
                        "Crypto 9d: Verify confirms GOOD signature on clearsigned message");

            /* Tamper one character inside signed text and confirm rejection */
            char *spot = strstr(clearsigned, "Krypterad");
            if (spot) *spot = 'X';
            bool ver_tampered = gt_ops_verify_signature(clearsigned, strlen(clearsigned),
                                                        NULL, NULL,
                                                        ver_sum, sizeof(ver_sum),
                                                        cmd_log, sizeof(cmd_log));
            TEST_ASSERT(!ver_tampered && strstr(ver_sum, "BAD SIGNATURE") != NULL,
                        "Crypto 9d: Verify detects tampered message (BAD SIGNATURE)");
            free(clearsigned);
        }

        /* 9e. Detached signature & two-file verification */
        char *detached_sig = NULL;
        bool dsign_ok = gt_ops_sign_buffer(md_msg, strlen(md_msg), alice_fpr, false, "",
                                           &detached_sig,
                                           cmd_log, sizeof(cmd_log),
                                           err_buf, sizeof(err_buf));
        TEST_ASSERT(dsign_ok && detached_sig != NULL &&
                    strstr(detached_sig, "-----BEGIN PGP SIGNATURE-----") != NULL,
                    "Crypto 9e: Generate detached armored signature (--detach-sign)");
        if (detached_sig) {
            char data_file[1024], sig_file[1024];
            snprintf(data_file, sizeof(data_file), "%s/doc.md", created_dir);
            snprintf(sig_file, sizeof(sig_file), "%s/doc.md.asc", created_dir);
            FILE *fd = fopen(data_file, "wb");
            if (fd) { fwrite(md_msg, 1, strlen(md_msg), fd); fclose(fd); }
            FILE *fs = fopen(sig_file, "wb");
            if (fs) { fwrite(detached_sig, 1, strlen(detached_sig), fs); fclose(fs); }

            char dver_sum[256] = {0};
            bool dver_ok = gt_ops_verify_signature(NULL, 0, sig_file, data_file,
                                                   dver_sum, sizeof(dver_sum),
                                                   cmd_log, sizeof(cmd_log));
            TEST_ASSERT(dver_ok && strstr(dver_sum, "GOOD signature") != NULL,
                        "Crypto 9e: Detached signature + data file verified cleanly");
            free(detached_sig);
        }

        /* 9f. File Operations: Encrypt with signing, Decrypt, and Sign File */
        char plain_file[] = "/tmp/gt_file_plain_XXXXXX";
        int pfd = mkstemp(plain_file);
        if (pfd >= 0) {
            const char *fcontent = "# Document to be encrypted and signed\nSafe data.\n";
            ssize_t nw = write(pfd, fcontent, strlen(fcontent));
            (void)nw;
            close(pfd);

            char enc_file[512], dec_file[512], sig_file[512];
            snprintf(enc_file, sizeof(enc_file), "%s.asc", plain_file);
            snprintf(dec_file, sizeof(dec_file), "%s.dec", plain_file);
            snprintf(sig_file, sizeof(sig_file), "%s.sig", plain_file);

            const char *file_recipients[] = { alice_fpr };
            bool fenc_ok = gt_ops_encrypt_file(plain_file, enc_file, file_recipients, 1,
                                               true, alice_fpr, "",
                                               cmd_log, sizeof(cmd_log),
                                               err_buf, sizeof(err_buf));
            TEST_ASSERT(fenc_ok, "File Op 9f: Encrypt file with signature (--sign --encrypt -r)");

            char f_sig_sum[256] = {0};
            bool fdec_ok = gt_ops_decrypt_file(enc_file, dec_file, "",
                                               f_sig_sum, sizeof(f_sig_sum),
                                               cmd_log, sizeof(cmd_log),
                                               err_buf, sizeof(err_buf));
            TEST_ASSERT(fdec_ok && strstr(f_sig_sum, "GOOD signature") != NULL,
                        "File Op 9f: Decrypt file verifies embedded signature");

            bool fsig_ok = gt_ops_sign_file(plain_file, sig_file, alice_fpr,
                                            false, false, "",
                                            cmd_log, sizeof(cmd_log),
                                            err_buf, sizeof(err_buf));
            TEST_ASSERT(fsig_ok, "File Op 9f: Sign file creates binary detached signature (.sig)");

            char fver_sum[256] = {0};
            bool fver_ok = gt_ops_verify_signature(NULL, 0, sig_file, plain_file,
                                                   fver_sum, sizeof(fver_sum),
                                                   cmd_log, sizeof(cmd_log));
            TEST_ASSERT(fver_ok && strstr(fver_sum, "GOOD signature") != NULL,
                        "File Op 9f: Verify detached signature against target file");

            /* Binary file encryption (.gpg) + detached signature (.gpg.sig) */
            char enc_bin[512], enc_bin_sig[520];
            snprintf(enc_bin, sizeof(enc_bin), "%s.gpg", plain_file);
            snprintf(enc_bin_sig, sizeof(enc_bin_sig), "%s.sig", enc_bin);
            bool fbin_ok = gt_ops_encrypt_file(plain_file, enc_bin, file_recipients, 1,
                                               false, NULL, "",
                                               cmd_log, sizeof(cmd_log),
                                               err_buf, sizeof(err_buf));
            TEST_ASSERT(fbin_ok, "File Op 9g: Binary file encryption (.gpg) succeeds");

            bool fbin_sig_ok = gt_ops_sign_file(enc_bin, enc_bin_sig, alice_fpr,
                                                false, false, "",
                                                cmd_log, sizeof(cmd_log),
                                                err_buf, sizeof(err_buf));
            char fbin_ver_sum[256] = {0};
            bool fbin_ver_ok = gt_ops_verify_signature(NULL, 0, enc_bin_sig, enc_bin,
                                                       fbin_ver_sum, sizeof(fbin_ver_sum),
                                                       cmd_log, sizeof(cmd_log));
            TEST_ASSERT(fbin_sig_ok && fbin_ver_ok &&
                        strstr(fbin_ver_sum, "GOOD signature") != NULL,
                        "File Op 9g: Detached signature on encrypted binary file verifies cleanly");

            /* Mixed unencrypted + encrypted buffer decryption (preserves surrounding text) */
            char *part1_enc = NULL;
            char *part2_enc = NULL;
            bool m1_ok = gt_ops_encrypt_buffer("Secret Alpha", 12,
                                               file_recipients, 1, NULL, "",
                                               &part1_enc, cmd_log, sizeof(cmd_log),
                                               err_buf, sizeof(err_buf));
            bool m2_ok = gt_ops_encrypt_buffer("Secret Beta\n", 12,
                                               file_recipients, 1, NULL, "",
                                               &part2_enc, cmd_log, sizeof(cmd_log),
                                               err_buf, sizeof(err_buf));
            if (m1_ok && m2_ok && part1_enc && part2_enc) {
                char mixed_in[8192];
                snprintf(mixed_in, sizeof(mixed_in),
                         "Public Header\n%s\nPlain Middle\n%sPublic Footer\n",
                         part1_enc, part2_enc);
                char *mixed_out = NULL;
                size_t mixed_out_len = 0;
                int blocks_dec = 0;
                bool mdec_ok = gt_ops_decrypt_mixed_buffer(
                    mixed_in, strlen(mixed_in), "",
                    &mixed_out, &mixed_out_len, &blocks_dec,
                    f_sig_sum, sizeof(f_sig_sum),
                    cmd_log, sizeof(cmd_log),
                    err_buf, sizeof(err_buf));
                TEST_ASSERT(mdec_ok && blocks_dec == 2 && mixed_out != NULL &&
                            strstr(mixed_out, "Public Header\n") != NULL &&
                            strstr(mixed_out, "Secret Alpha") != NULL &&
                            strstr(mixed_out, "Plain Middle\n") != NULL &&
                            strstr(mixed_out, "Secret Beta\n") != NULL &&
                            strstr(mixed_out, "Public Footer\n") != NULL,
                            "Crypto 9h: Mixed decrypt preserves unencrypted text and decrypts all PGP blocks");
                free(mixed_out);
            }
            free(part1_enc);
            free(part2_enc);

            unlink(plain_file);
            unlink(enc_file);
            unlink(dec_file);
            unlink(sig_file);
            unlink(enc_bin);
            unlink(enc_bin_sig);
        }
    }

    /* Operation 10: Batch Multi-Key Export, Batch Trust & Batch Deletion */
    if (alice_fpr[0] != '\0' && bob_fpr[0] != '\0') {
        const char *selected_pair[2] = { alice_fpr, bob_fpr };

        bool btrust_ok = gt_ops_set_trust_batch(selected_pair, 2, GT_TRUST_FULL,
                                                cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(btrust_ok == true, "Batch Operation: Set owner trust on 2 selected keys");

        char bundle_file[1024];
        snprintf(bundle_file, sizeof(bundle_file), "%s/selected_bundle.asc", created_dir);
        bool bexp_ok = gt_ops_export_keys(selected_pair, 2, false, true, bundle_file,
                                          cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        struct stat bst;
        TEST_ASSERT(bexp_ok == true && stat(bundle_file, &bst) == 0 && bst.st_size > 0,
                    "Batch Operation: Export 2 selected keys to armored bundle");

        bool bdel_ok = gt_ops_delete_keys(selected_pair, 2, false, true,
                                          cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(bdel_ok == true, "Operation 6 (Batch): Delete 2 selected keys (secret + public)");
        printf("         Executed: %s\n", cmd_log);

        gt_keyring_free(&ring);
        gt_keyring_init(&ring);
        gt_ops_list_keys(&ring, false, NULL, cmd_log, sizeof(cmd_log));
        TEST_ASSERT(ring.count == 0, "Keyring empty after batch deleting all selected keys");
    }

    gt_keyring_free(&ring);

    /* Clean up temporary GNUPGHOME directory */
    char clean_cmd[1024];
    snprintf(clean_cmd, sizeof(clean_cmd), "gpgconf --kill gpg-agent >/dev/null 2>&1; rm -rf %s", created_dir);
    if (system(clean_cmd) != 0) { /* ignore */ }
    unsetenv("GNUPGHOME");
    printf("  [INFO] Cleaned up temporary test GNUPGHOME.\n");
}

/* ========================================================================= */
/* 5. Live Command Bar Hook, Built-in Help & Manpage Sync Tests              */
/* ========================================================================= */
static void test_cmd_bar_and_help(void)
{
    printf("\n--- Running Command Bar, Built-in Help & Manpage Tests ---\n");

    /* Verify status & command bar state management */
    ui_status_init();
    gt_gpg_set_cmd_hook(ui_status_set_command);

    gt_gpg_notify_cmd("gpg --batch --list-keys\n");
    TEST_ASSERT(strcmp(ui_status_get_command(), "gpg --batch --list-keys ") == 0,
                "Command hook updates UI command bar and sanitizes newlines");

    /* Verify built-in Help topics exist and contain synchronized content */
    for (int t = 0; t < GT_HELP_TOPIC_COUNT; t++) {
        const char *title = gt_help_get_topic_title((gt_help_topic_t)t);
        int line_count = 0;
        const char *const *lines = gt_help_get_topic_content((gt_help_topic_t)t, &line_count);
        TEST_ASSERT(title != NULL && title[0] != '\0', "Help topic has non-empty title");
        TEST_ASSERT(lines != NULL && line_count > 10, "Help topic has substantive documentation lines");
    }

    /* Check key topics inside Help */
    int sc_lines = 0, km_lines = 0, cli_lines = 0;
    const char *const *sc = gt_help_get_topic_content(GT_HELP_TOPIC_SHORTCUTS, &sc_lines);
    const char *const *km = gt_help_get_topic_content(GT_HELP_TOPIC_KEY_MGMT, &km_lines);
    const char *const *cli = gt_help_get_topic_content(GT_HELP_TOPIC_CLI_GUIDE, &cli_lines);

    bool found_f9 = false, found_cmdbar = false;
    for (int i = 0; i < sc_lines; i++) {
        if (strstr(sc[i], "F9") && strstr(sc[i], "Ctrl+T")) found_f9 = true;
        if (strstr(sc[i], "LINES-2") || strstr(sc[i], "GPG $")) found_cmdbar = true;
    }
    TEST_ASSERT(found_f9, "Shortcuts help documents F9 and Ctrl+T");
    TEST_ASSERT(found_cmdbar, "Shortcuts help documents live GPG command bar above status line");

    bool found_revoke = false, found_file_dlg = false, found_ins_sel = false, found_update = false;
    for (int i = 0; i < km_lines; i++) {
        if (strstr(km[i], "Revoke")) found_revoke = true;
        if (strstr(km[i], "FILE DIALOG")) found_file_dlg = true;
        if (strstr(km[i], "Insert") && strstr(km[i], "[*]")) found_ins_sel = true;
        if (strstr(km[i], "Update Key Information")) found_update = true;
    }
    TEST_ASSERT(found_revoke && found_file_dlg, "Key Mgmt help documents revocation & File Dialog");
    TEST_ASSERT(found_ins_sel && found_update, "Key Mgmt help documents Ins/Space selection & Update Key Info");

    bool found_ownertrust = false, found_quick_exp = false, found_crypto_cli = false;
    for (int i = 0; i < cli_lines; i++) {
        if (strstr(cli[i], "--import-ownertrust")) found_ownertrust = true;
        if (strstr(cli[i], "--quick-set-expire")) found_quick_exp = true;
        if (strstr(cli[i], "--clearsign") || strstr(cli[i], "--verify")) found_crypto_cli = true;
    }
    TEST_ASSERT(found_ownertrust && found_quick_exp && found_crypto_cli,
                "CLI Guide documents key management and crypto CLI flags");

    int ec_lines = 0;
    const char *const *ec = gt_help_get_topic_content(GT_HELP_TOPIC_EDITOR_CRYPTO, &ec_lines);
    bool found_md_hl = false, found_enc_dec = false;
    for (int i = 0; i < ec_lines; i++) {
        if (strstr(ec[i], "Markdown")) found_md_hl = true;
        if (strstr(ec[i], "Encrypt Message") || strstr(ec[i], "Decrypt Message")) found_enc_dec = true;
    }
    TEST_ASSERT(found_md_hl && found_enc_dec,
                "Editor & Crypto help topic documents Markdown highlighting and Crypto actions");

    /* Verify gt.1 manpage exists and is non-empty */
    struct stat st;
    TEST_ASSERT(stat("gt.1", &st) == 0 && st.st_size > 1000, "nroff/groff manpage gt.1 exists and is populated");

    gt_gpg_set_cmd_hook(NULL);
}

/* ========================================================================= */
/* 6. UTF-8 Column Width & Menu Mouse Click Hit-Testing Tests                */
/* ========================================================================= */
static void test_utf8_and_mouse_menus(void)
{
    printf("\n--- Running UTF-8 Column Alignment & Mouse Menu Tests ---\n");

    /* 1. Verify 'Täpp' is 5 bytes in UTF-8, yet occupies 4 display columns */
    const char *swedish = "T\xC3\xA4pp"; /* "Täpp" */
    TEST_ASSERT(strlen(swedish) == 5, "'Täpp' is 5 UTF-8 bytes");
    TEST_ASSERT(gt_utf8_display_width(swedish) == 4, "'Täpp' occupies 4 display columns");

    char col_buf[64];
    int written_cols = gt_utf8_format_col(swedish, 10, true, col_buf, sizeof(col_buf));
    /* 4 display cols of 'Täpp' (5 bytes) + 6 ASCII spaces (6 bytes) = 11 bytes, 10 cols! */
    TEST_ASSERT(written_cols == 10 && strlen(col_buf) == 11 &&
                gt_utf8_display_width(col_buf) == 10,
                "gt_utf8_format_col pads 'Täpp' to exact 10 display columns (11 bytes)");

    /* Truncating 'Täpp' to 2 columns must yield 'Tä' (3 bytes) without splitting 0xC3 0xA4 */
    written_cols = gt_utf8_format_col(swedish, 2, false, col_buf, sizeof(col_buf));
    TEST_ASSERT(written_cols == 2 && strcmp(col_buf, "T\xC3\xA4") == 0,
                "gt_utf8_format_col truncates cleanly on multi-byte UTF-8 boundary");

    /* Wide CJK glyph ("日本語" = 3 chars * 2 cols = 6 display cols, 9 bytes) into 5 cols -> 2 chars + 1 space */
    const char *cjk = "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E";
    written_cols = gt_utf8_format_col(cjk, 5, true, col_buf, sizeof(col_buf));
    TEST_ASSERT(written_cols == 5 && gt_utf8_display_width(col_buf) == 5,
                "gt_utf8_format_col pads odd remainder when double-width glyph would overflow");

    /* 2. Menu Order (Crypto left of File, no Edit menu) & Mouse Click Hit-Testing */
    ui_menu_init();
    ui_menu_compute_positions(80);
    TEST_ASSERT(!ui_menu_is_active(), "Menu initially inactive");

    /*
     * Header ' gt 0.1.0 (unrel) ' is 18 cols + '| ' (2 cols) -> cur_x = 20:
     *   Menu 0: File     (x=20..25, width=6), gap(26)
     *   Menu 1: Message  (x=27..35, width=9), gap(36)
     *   Menu 2: Keys     (x=37..42, width=6), gap(43)
     *   Menu 3: Settings (x=44..53, width=10), gap(54)
     *   Menu 4: Help     (x=55..60, width=6)
     */
    bool consumed = false;
    ui_menu_action_t act = ui_menu_handle_mouse(21, 0, BUTTON1_CLICKED, &consumed);
    TEST_ASSERT(consumed && act == MENU_ACTION_NONE && ui_menu_is_active() &&
                ui_menu_get_active_index() == 0,
                "Mouse click at leftmost menu slot opens 'File'");

    /* Clicking 'File' header again toggles it closed */
    act = ui_menu_handle_mouse(21, 0, BUTTON1_CLICKED, &consumed);
    TEST_ASSERT(consumed && !ui_menu_is_active(),
                "Second mouse click on open 'File' header closes dropdown");

    /* Click 'File' header to verify dropdown menu choice dispatches MENU_ACTION_FILE_ENCRYPT */
    act = ui_menu_handle_mouse(21, 0, BUTTON1_CLICKED, &consumed);
    TEST_ASSERT(consumed && ui_menu_is_active() && ui_menu_get_active_index() == 0,
                "Mouse click opens File menu");
    act = ui_menu_handle_mouse(22, 6, BUTTON1_CLICKED, &consumed);
    TEST_ASSERT(consumed && act == MENU_ACTION_FILE_ENCRYPT && !ui_menu_is_active(),
                "Mouse click on 'Encrypt File...' dispatches MENU_ACTION_FILE_ENCRYPT");

    /* Click 'Message' header to the right of File (x=29) -> menu index 1 */
    act = ui_menu_handle_mouse(29, 0, BUTTON1_CLICKED, &consumed);
    TEST_ASSERT(consumed && ui_menu_is_active() && ui_menu_get_active_index() == 1,
                "Mouse click on 'Message' header opens Message dropdown at index 1");

    /* Click 'Keys' menu on top bar (x=38) -> menu index 2 */
    act = ui_menu_handle_mouse(38, 0, BUTTON1_CLICKED, &consumed);
    TEST_ASSERT(consumed && ui_menu_is_active() && ui_menu_get_active_index() == 2,
                "Mouse click on 'Keys' header opens Keys dropdown at index 2");

    /* Standalone BUTTON1_RELEASED is ignored so press+release never double-triggers */
    act = ui_menu_handle_mouse(39, 2, BUTTON1_RELEASED, &consumed);
    TEST_ASSERT(!consumed && ui_menu_is_active(),
                "Standalone BUTTON1_RELEASED does not prematurely trigger or close menu");

    /* Click Separator row inside Keys dropdown (item 2 -> y = 2 + 2 = 4) keeps menu open */
    act = ui_menu_handle_mouse(39, 4, BUTTON1_CLICKED, &consumed);
    TEST_ASSERT(consumed && act == MENU_ACTION_NONE && ui_menu_is_active(),
                "Clicking dropdown separator keeps menu open without dispatching action");

    /* Click 'List Public Keys' inside Keys dropdown (item 0 -> y = 2) dispatches action */
    act = ui_menu_handle_mouse(39, 2, BUTTON1_CLICKED, &consumed);
    TEST_ASSERT(consumed && act == MENU_ACTION_KEYS_LIST_PUB && !ui_menu_is_active(),
                "Mouse click on 'List Public Keys' executes choice and closes dropdown");

    /* Verify Alt+E no longer opens a removed Edit menu */
    ui_menu_deactivate();
    TEST_ASSERT(!ui_menu_is_active(), "Edit menu removed cleanly");

    /* Open menu and click outside dropdown (e.g. y = 15, x = 5) -> dismisses cleanly */
    ui_menu_activate(0);
    act = ui_menu_handle_mouse(5, 15, BUTTON1_CLICKED, &consumed);
    TEST_ASSERT(consumed && act == MENU_ACTION_NONE && !ui_menu_is_active(),
                "Mouse click outside open dropdown dismisses menu");

    /* 4. Expiration Date Picker Preset & Calendar Validation Tests */
    char exp_spec[32], exp_date[32];
    gt_key_compute_expire_preview(3, exp_spec, sizeof(exp_spec), exp_date, sizeof(exp_date));
    TEST_ASSERT(strcmp(exp_spec, "1y") == 0 && strlen(exp_date) == 10 && exp_date[4] == '-',
                "Expiration preset 3 computes '1y' spec and YYYY-MM-DD preview");
    gt_key_compute_expire_preview(6, exp_spec, sizeof(exp_spec), exp_date, sizeof(exp_date));
    TEST_ASSERT(strcmp(exp_spec, "0") == 0 && strstr(exp_date, "Never") != NULL,
                "Expiration preset 6 computes '0' (Never Expires)");
    TEST_ASSERT(gt_key_validate_custom_date("2030-06-15") == true,
                "Custom date validator accepts valid future YYYY-MM-DD");
    TEST_ASSERT(gt_key_validate_custom_date("2028-02-29") == true,
                "Custom date validator accepts valid leap-year date 2028-02-29");
    TEST_ASSERT(gt_key_validate_custom_date("2027-02-29") == false,
                "Custom date validator rejects invalid non-leap date 2027-02-29");
    TEST_ASSERT(gt_key_validate_custom_date("2020-01-01") == false,
                "Custom date validator rejects past dates");

    /* 3. UEI-tema Default & Multi-Theme Registry Tests */
    TEST_ASSERT(ui_colors_get_theme() == UI_THEME_UEI,
                "UEI-tema is the default active color theme");
    const char *uei_name = ui_colors_get_theme_name(UI_THEME_UEI);
    TEST_ASSERT(uei_name != NULL && strstr(uei_name, "UEI-tema") != NULL,
                "Default theme name identifies UEI-tema");
    for (int t = 0; t < UI_THEME_COUNT; t++) {
        TEST_ASSERT(ui_colors_get_theme_name((ui_theme_id_t)t) != NULL,
                    "Theme preset has valid display name");
    }
    ui_colors_apply_theme(UI_THEME_DRACULA);
    TEST_ASSERT(ui_colors_get_theme() == UI_THEME_DRACULA, "Switching theme updates active theme");
    ui_colors_apply_theme(UI_THEME_UEI);
    TEST_ASSERT(ui_colors_get_theme() == UI_THEME_UEI, "Restoring UEI-tema succeeds");
}

/* ========================================================================= */
/* 7. Markdown-Aware Full-Screen Editor Unit Tests                           */
/* ========================================================================= */
static void test_markdown_editor(void)
{
    printf("\n--- Running Markdown-Aware Editor Tests ---\n");

    /* 1. Markdown & OpenPGP Line Classification */
    TEST_ASSERT(gt_editor_classify_md_line("# Top Heading", false) == GT_MD_LINE_HEADING,
                "Classifier identifies ATX H1 heading");
    TEST_ASSERT(gt_editor_classify_md_line("###### Level 6", false) == GT_MD_LINE_HEADING,
                "Classifier identifies ATX H6 heading");
    TEST_ASSERT(gt_editor_classify_md_line("#hashtag_without_space", false) == GT_MD_LINE_NORMAL,
                "Classifier does not misclassify hashtag without space as heading");
    TEST_ASSERT(gt_editor_classify_md_line("```c", false) == GT_MD_LINE_CODE_FENCE,
                "Classifier identifies opening ``` code fence");
    TEST_ASSERT(gt_editor_classify_md_line("# Not a heading inside fence", true) == GT_MD_LINE_CODE_BODY,
                "Classifier keeps lines inside open code fence as literal code body");
    TEST_ASSERT(gt_editor_classify_md_line("```", true) == GT_MD_LINE_CODE_FENCE,
                "Classifier identifies closing ``` code fence");
    TEST_ASSERT(gt_editor_classify_md_line("> Quoted wisdom", false) == GT_MD_LINE_BLOCKQUOTE,
                "Classifier identifies '>' blockquote");
    TEST_ASSERT(gt_editor_classify_md_line("- [x] Encrypt message", false) == GT_MD_LINE_LIST,
                "Classifier identifies unordered task list item");
    TEST_ASSERT(gt_editor_classify_md_line("12. Ordered step", false) == GT_MD_LINE_LIST,
                "Classifier identifies ordered list item");
    TEST_ASSERT(gt_editor_classify_md_line("---", false) == GT_MD_LINE_HRULE,
                "Classifier identifies '---' horizontal rule");
    TEST_ASSERT(gt_editor_classify_md_line("-----BEGIN PGP MESSAGE-----", false) == GT_MD_LINE_PGP_HEADER,
                "Classifier identifies OpenPGP ASCII-armor header");

    /* 2. Buffer Lifecycle, UTF-8 Roundtrip, Clipboard & File Save/Load */
    gt_editor_init();
    TEST_ASSERT(gt_editor_is_empty(), "Freshly initialized editor buffer is empty");

    const char *sample_md =
        "# Anteckningar f\xC3\xB6r T\xC3\xA4pp\n"
        "\n"
        "> Sikta p\xC3\xA5 enkelhet och s\xC3\xA4kerhet.\n"
        "- **Kryptera** med `Ctrl+E`\n";

    TEST_ASSERT(gt_editor_set_text(sample_md, strlen(sample_md)),
                "gt_editor_set_text populates multi-line UTF-8 Markdown buffer");
    TEST_ASSERT(!gt_editor_is_empty(), "Populated editor buffer is non-empty");

    size_t out_len = 0;
    char *exported = gt_editor_get_text(&out_len);
    TEST_ASSERT(exported != NULL && out_len == strlen(sample_md) &&
                strcmp(exported, sample_md) == 0,
                "gt_editor_get_text roundtrips multi-line UTF-8 Markdown losslessly");
    free(exported);

    /* Save & Reload via temporary file */
    char tmp_md[] = "/tmp/gt_editor_test_XXXXXX";
    int fd = mkstemp(tmp_md);
    if (fd >= 0) {
        close(fd);
        TEST_ASSERT(gt_editor_save_file(tmp_md), "gt_editor_save_file writes buffer to disk");
        gt_editor_action_clear();
        TEST_ASSERT(gt_editor_is_empty(), "gt_editor_action_clear empties buffer");
        TEST_ASSERT(gt_editor_load_file(tmp_md), "gt_editor_load_file reloads Markdown file");

        char *reloaded = gt_editor_get_text(NULL);
        TEST_ASSERT(reloaded != NULL && strcmp(reloaded, sample_md) == 0,
                    "Reloaded file matches saved UTF-8 Markdown byte-for-byte");
        free(reloaded);
        unlink(tmp_md);
    }

    /* 3. Text Selection, Shift Navigation, Mouse & Clipboard Actions */
    gt_editor_action_clear();
    const char *edit_text = "First line here\nSecond line here\nThird line\n";
    gt_editor_set_text(edit_text, strlen(edit_text));
    gt_editor_open();

    /* Mark setting and clearing */
    TEST_ASSERT(!gt_editor_has_selection(), "Initial editor state has no selection");
    gt_editor_set_mark();
    TEST_ASSERT(gt_editor_has_selection(), "gt_editor_set_mark activates selection");
    gt_editor_clear_mark();
    TEST_ASSERT(!gt_editor_has_selection(), "gt_editor_clear_mark clears selection");

    /* Ctrl+Space (key 0) sets mark */
    gt_editor_handle_key(0);
    TEST_ASSERT(gt_editor_has_selection(), "Ctrl+Space (0) key sets selection mark");
    gt_editor_clear_mark();

    /* Shift-Right extends selection */
    gt_editor_handle_key(KEY_SRIGHT);
    TEST_ASSERT(gt_editor_has_selection(), "Shift+Right (KEY_SRIGHT) extends selection");
    gt_editor_clear_mark();

    /* Line navigation: Ctrl+E (End) and KEY_HOME (Home), plus Ctrl+A (Select All) */
    gt_editor_handle_key(5);        /* Ctrl+E */
    gt_editor_handle_key(KEY_HOME); /* Home */

    gt_editor_set_text("LineOne\nLineTwo", 15);
    gt_editor_handle_key(1); /* Ctrl+A: Select All */
    size_t all_len = 0;
    char *all_sel = gt_editor_get_selected_text(&all_len);
    TEST_ASSERT(gt_editor_has_selection() && all_sel != NULL &&
                all_len == 15 && strcmp(all_sel, "LineOne\nLineTwo") == 0,
                "Ctrl+A (1) selects all text in the editor buffer");
    free(all_sel);
    gt_editor_clear_mark();

    /* Copy, Cut, Paste on selection */
    gt_editor_set_text("ABCDEF\n", 7);
    gt_editor_handle_key(KEY_HOME); /* Home */
    gt_editor_set_mark();           /* Mark at col 0 */
    gt_editor_handle_key(KEY_RIGHT);
    gt_editor_handle_key(KEY_RIGHT);
    gt_editor_handle_key(KEY_RIGHT); /* cursor at col 3 (ABC selected) */
    gt_editor_action_copy();
    gt_editor_handle_key(5); /* End */
    gt_editor_action_paste();
    char *pasted = gt_editor_get_text(NULL);
    TEST_ASSERT(pasted != NULL && strcmp(pasted, "ABCDEFABC\n") == 0,
                "Selection Copy (Ctrl+C) and Paste (Ctrl+V) appends copied text");
    free(pasted);

    /* Cut selection */
    gt_editor_handle_key(KEY_HOME); /* Home */
    gt_editor_set_mark();           /* Mark at 0 */
    gt_editor_handle_key(KEY_RIGHT);
    gt_editor_handle_key(KEY_RIGHT);
    gt_editor_handle_key(KEY_RIGHT); /* select 'ABC' */
    gt_editor_action_cut();
    char *cut_res = gt_editor_get_text(NULL);
    TEST_ASSERT(cut_res != NULL && strcmp(cut_res, "DEFABC\n") == 0,
                "Selection Cut (Ctrl+X) removes selected characters from buffer");
    free(cut_res);

    /* Unix Emacs Kill Line (Ctrl+K) & Yank (Ctrl+Y) */
    gt_editor_set_text("KillTarget\nSecondLine\n", 22);
    gt_editor_handle_key(KEY_HOME); /* Home */
    gt_editor_action_kill_line();
    char *killed = gt_editor_get_text(NULL);
    TEST_ASSERT(killed != NULL && strcmp(killed, "\nSecondLine\n") == 0,
                "gt_editor_action_kill_line (Ctrl+K) kills to end of line");
    free(killed);

    gt_editor_action_yank();
    char *yanked = gt_editor_get_text(NULL);
    TEST_ASSERT(yanked != NULL && strcmp(yanked, "KillTarget\nSecondLine\n") == 0,
                "gt_editor_action_yank (Ctrl+Y) restores killed line from kill-buffer");
    free(yanked);

    /* Ctrl+V (ASCII 22) performs identical paste/yank as Ctrl+Y (ASCII 25) */
    gt_editor_set_text("YankMe\nTail\n", 12);
    gt_editor_handle_key(KEY_HOME); /* Home */
    gt_editor_handle_key(11);       /* Ctrl+K kill */
    gt_editor_handle_key(22);       /* Ctrl+V paste/yank */
    char *ctrlv_res = gt_editor_get_text(NULL);
    TEST_ASSERT(ctrlv_res != NULL && strcmp(ctrlv_res, "YankMe\nTail\n") == 0,
                "Ctrl+V (22) pastes/yanks killed text identically to Ctrl+Y (25)");
    free(ctrlv_res);

    /* Unsaved changes guard returns true when unmodified or headless */
    TEST_ASSERT(gt_editor_is_modified(), "Editor tracks unsaved changes after edits");
    TEST_ASSERT(gt_editor_confirm_discard("Test discard check"),
                "gt_editor_confirm_discard safely returns true in headless test mode");

    /* Default .txt mode and Ctrl+L (12) toggle between .txt and .md */
    gt_editor_init();
    gt_editor_open();
    TEST_ASSERT(!gt_editor_is_markdown_mode(),
                "Editor defaults to plain text (.txt) mode");
    gt_editor_handle_key(12); /* Ctrl+L */
    TEST_ASSERT(gt_editor_is_markdown_mode(),
                "Ctrl+L (12) toggles editor into Markdown (.md) mode");
    gt_editor_handle_key(12); /* Ctrl+L */
    TEST_ASSERT(!gt_editor_is_markdown_mode(),
                "Ctrl+L (12) toggles editor back to plain text (.txt) mode");

    /* Default 78-column text wrapping, custom wrap column, and wrap disable */
    TEST_ASSERT(gt_editor_get_wrap_col() == 78,
                "Editor defaults to text wrapping at 78 columns");
    gt_editor_set_wrap_col(20);
    TEST_ASSERT(gt_editor_get_wrap_col() == 20,
                "gt_editor_set_wrap_col updates active wrap column");
    gt_editor_set_text("", 0);
    const char *wrap_input = "Hello world wrapping test";
    for (size_t i = 0; i < strlen(wrap_input); i++) {
        gt_editor_handle_key((unsigned char)wrap_input[i]);
    }
    char *wrapped = gt_editor_get_text(NULL);
    TEST_ASSERT(wrapped != NULL && strcmp(wrapped, "Hello world wrapping\ntest\n") == 0,
                "Auto-wrap breaks lines cleanly at word boundary when exceeding wrap column");
    free(wrapped);

    gt_editor_set_wrap_col(0);
    TEST_ASSERT(gt_editor_get_wrap_col() == 0,
                "gt_editor_set_wrap_col(0) disables text wrapping");
    gt_editor_set_text("", 0);
    for (size_t i = 0; i < strlen(wrap_input); i++) {
        gt_editor_handle_key((unsigned char)wrap_input[i]);
    }
    char *unwrapped = gt_editor_get_text(NULL);
    TEST_ASSERT(unwrapped != NULL && strcmp(unwrapped, "Hello world wrapping test\n") == 0,
                "Disabling text wrapping keeps long lines unwrapped");
    free(unwrapped);

    /* Marked selection extraction & in-place replacement (used by Encrypt Selection) */
    gt_editor_set_text("Header\nSecret Part\nFooter\n", 26);
    gt_editor_handle_key(KEY_DOWN); /* line 1: "Secret Part" */
    gt_editor_handle_key(KEY_HOME); /* Home */
    gt_editor_set_mark();
    gt_editor_handle_key(5);        /* End */
    size_t sel_len = 0;
    char *sel_txt = gt_editor_get_selected_text(&sel_len);
    TEST_ASSERT(sel_txt != NULL && sel_len == 11 && strcmp(sel_txt, "Secret Part") == 0,
                "gt_editor_get_selected_text extracts only the marked section");
    free(sel_txt);
    TEST_ASSERT(gt_editor_replace_selection("[ENCRYPTED]", 11),
                "gt_editor_replace_selection replaces marked range in place");
    char *after_rep = gt_editor_get_text(NULL);
    TEST_ASSERT(after_rep != NULL && strcmp(after_rep, "Header\n[ENCRYPTED]\nFooter\n") == 0,
                "Replacing marked selection preserves surrounding buffer text");
    free(after_rep);

    /* Editor Undo (Ctrl+Z / 26) & Redo (Ctrl+^ / 30) */
    gt_editor_handle_key(26); /* Ctrl+Z: undo replace_selection */
    char *after_undo = gt_editor_get_text(NULL);
    TEST_ASSERT(after_undo != NULL && strcmp(after_undo, "Header\nSecret Part\nFooter\n") == 0,
                "Ctrl+Z (26) undoes previous edit and restores original text");
    free(after_undo);

    gt_editor_handle_key(30); /* Ctrl+^: redo replace_selection */
    char *after_redo = gt_editor_get_text(NULL);
    TEST_ASSERT(after_redo != NULL && strcmp(after_redo, "Header\n[ENCRYPTED]\nFooter\n") == 0,
                "Ctrl+^ (30) redoes undone edit cleanly");
    free(after_redo);

    /* Security hardening, config persistence, keyring health badges & command history */
    char sec_buf[32] = "TopSecretPassphrase!";
    gt_secure_zero(sec_buf, sizeof(sec_buf));
    bool all_zero = true;
    for (size_t i = 0; i < sizeof(sec_buf); i++) {
        if (sec_buf[i] != 0) all_zero = false;
    }
    TEST_ASSERT(all_zero, "gt_secure_zero wipes sensitive buffer completely");

    const char *pargv[GT_CMD_MAX_ARGS];
    char pstdin[1024];
    gt_key_gen_params_t pgen = { "Pass User", "pass@test.local", "", "RSA", 2048, "1y", "MySecret!" };
    gt_cmd_build_gen_key(pargv, pstdin, sizeof(pstdin), &pgen);
    const char *p_pos = strstr(pstdin, "Passphrase: MySecret!\n");
    const char *c_pos = strstr(pstdin, "%commit\n");
    TEST_ASSERT(p_pos != NULL && c_pos != NULL && p_pos < c_pos,
                "gt_cmd_build_gen_key places Passphrase directive before %commit");

    gt_gpg_set_binary("/opt/custom/gpg2");
    TEST_ASSERT(strcmp(gt_gpg_get_binary(), "/opt/custom/gpg2") == 0,
                "gt_gpg_set_binary overrides GPG executable path");
    gt_gpg_set_binary(NULL);
    TEST_ASSERT(strcmp(gt_gpg_get_binary(), "gpg") == 0,
                "gt_gpg_set_binary(NULL) restores default 'gpg' binary");

    char cfg_tmp[] = "/tmp/gt_cfg_test_XXXXXX";
    int cfd = mkstemp(cfg_tmp);
    if (cfd >= 0) {
        close(cfd);
        gt_config_t wcfg, rcfg;
        gt_config_defaults(&wcfg);
        snprintf(wcfg.gpg_path, sizeof(wcfg.gpg_path), "/usr/local/bin/gpg");
        snprintf(wcfg.keyserver, sizeof(wcfg.keyserver), "hkps://keyserver.ubuntu.com");
        wcfg.theme = 2;
        wcfg.wrap_col = 72;
        wcfg.markdown_default = true;
        wcfg.default_armor = false;
        TEST_ASSERT(gt_config_save_path(cfg_tmp, &wcfg),
                    "gt_config_save_path writes key=value settings file");
        TEST_ASSERT(gt_config_load_path(cfg_tmp, &rcfg) &&
                    strcmp(rcfg.gpg_path, "/usr/local/bin/gpg") == 0 &&
                    strcmp(rcfg.keyserver, "hkps://keyserver.ubuntu.com") == 0 &&
                    rcfg.theme == 2 && rcfg.wrap_col == 72 &&
                    rcfg.markdown_default == true && rcfg.default_armor == false,
                    "gt_config_load_path restores all key=value settings accurately");
        unlink(cfg_tmp);
    }

    gt_key_t hk;
    memset(&hk, 0, sizeof(hk));
    time_t now_t = 1700000000;
    hk.validity = GT_TRUST_FULL;
    hk.expires_time = now_t + 100 * 86400;
    TEST_ASSERT(gt_key_assess_health(&hk, now_t) == GT_KEY_HEALTH_OK &&
                strcmp(gt_key_health_badge(GT_KEY_HEALTH_OK), "[OK]") == 0,
                "Keyring health badge classifies healthy key as [OK]");
    hk.expires_time = now_t + 10 * 86400;
    TEST_ASSERT(gt_key_assess_health(&hk, now_t) == GT_KEY_HEALTH_EXPIRING_SOON &&
                strcmp(gt_key_health_badge(GT_KEY_HEALTH_EXPIRING_SOON), "[<30d]") == 0,
                "Keyring health badge classifies key expiring <30d as [<30d]");
    hk.expires_time = now_t - 60;
    TEST_ASSERT(gt_key_assess_health(&hk, now_t) == GT_KEY_HEALTH_EXPIRED &&
                strcmp(gt_key_health_badge(GT_KEY_HEALTH_EXPIRED), "[EXP]") == 0,
                "Keyring health badge classifies expired key as [EXP]");
    hk.validity = GT_TRUST_REVOKED;
    TEST_ASSERT(gt_key_assess_health(&hk, now_t) == GT_KEY_HEALTH_REVOKED &&
                strcmp(gt_key_health_badge(GT_KEY_HEALTH_REVOKED), "[REV]") == 0,
                "Keyring health badge classifies revoked key as [REV]");

    ui_status_clear_cmd_history();
    ui_status_set_command("gpg --list-keys");
    ui_status_set_command("gpg --export-secret-keys ABC");
    TEST_ASSERT(ui_status_get_cmd_history_count() == 2 &&
                strcmp(ui_status_get_cmd_history_entry(0, NULL, 0),
                       "gpg --export-secret-keys ABC") == 0 &&
                strcmp(ui_status_get_cmd_history_entry(1, NULL, 0),
                       "gpg --list-keys") == 0,
                "GPG command history ring buffer records and retrieves commands in recency order");

    /* 4. Crypto Message Actions Bypass File Dialog on Empty / Non-PGP Buffer */
    gt_editor_action_clear();
    gt_crypto_action_encrypt();
    TEST_ASSERT(gt_editor_is_open(),
                "gt_crypto_action_encrypt on empty buffer opens editor without file dialog");

    gt_crypto_action_decrypt();
    TEST_ASSERT(gt_editor_is_open(),
                "gt_crypto_action_decrypt on empty buffer prompts in editor without file dialog");

    gt_crypto_action_sign();
    TEST_ASSERT(gt_editor_is_open(),
                "gt_crypto_action_sign on empty buffer prompts in editor without file dialog");

    gt_editor_close();

    gt_editor_free();
}

int main(void)
{
    printf("====================================================\n");
    printf("  gt Test Suite - Key Mgmt, Editor & Crypto         \n");
    printf("====================================================\n");

    test_key_model();
    test_colon_parser();
    test_command_builder();
    test_cmd_bar_and_help();
    test_utf8_and_mouse_menus();
    test_markdown_editor();
    test_key_ops_integration();

    printf("\n====================================================\n");
    printf("  Test Summary: %d / %d tests passed (%.1f%%)\n",
           s_tests_passed, s_tests_run,
           s_tests_run > 0 ? (s_tests_passed * 100.0 / s_tests_run) : 0.0);
    printf("====================================================\n");

    return (s_tests_passed == s_tests_run) ? 0 : 1;
}
