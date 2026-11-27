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

#include "model/key.h"
#include "gpg/gpg_cmd.h"
#include "gpg/gpg_runner.h"
#include "gpg/gpg_parse.h"
#include "gpg/gpg_ops.h"
#include "ui/status.h"
#include "ui/help_view.h"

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

    /* Operation 4: Export public key */
    char export_file[1024];
    snprintf(export_file, sizeof(export_file), "%s/alice_pub.asc", created_dir);
    if (alice_fpr[0] != '\0') {
        bool exp_ok = gt_ops_export_key(alice_fpr, false, true, export_file, cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(exp_ok == true, "Operation 4: Export public key to armored file");
        struct stat st;
        TEST_ASSERT(stat(export_file, &st) == 0 && st.st_size > 0, "Exported public key file exists and non-empty");
        printf("         Executed: %s\n", cmd_log);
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
    if (bob_key && alice_fpr[0]) {
        bool sign_ok = gt_ops_sign_key(bob_key->fingerprint, alice_fpr, false, cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(sign_ok == true, "Operation 5: Sign key with another key on keyring");
        printf("         Executed: %s\n", cmd_log);
    }

    /* Operation 7: Delete key */
    if (alice_fpr[0] != '\0') {
        /* First delete secret key, then public key */
        gt_ops_delete_key(alice_fpr, true, cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        bool del_ok = gt_ops_delete_key(alice_fpr, false, cmd_log, sizeof(cmd_log), err_buf, sizeof(err_buf));
        TEST_ASSERT(del_ok == true, "Operation 6: Delete key from keyring");
        printf("         Executed: %s\n", cmd_log);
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

    bool found_revoke = false, found_file_dlg = false;
    for (int i = 0; i < km_lines; i++) {
        if (strstr(km[i], "Revoke")) found_revoke = true;
        if (strstr(km[i], "FILE DIALOG")) found_file_dlg = true;
    }
    TEST_ASSERT(found_revoke && found_file_dlg, "Key Mgmt help documents revocation & File Dialog");

    bool found_ownertrust = false;
    for (int i = 0; i < cli_lines; i++) {
        if (strstr(cli[i], "--import-ownertrust")) found_ownertrust = true;
    }
    TEST_ASSERT(found_ownertrust, "CLI Guide documents --import-ownertrust");

    /* Verify gt.1 manpage exists and is non-empty */
    struct stat st;
    TEST_ASSERT(stat("gt.1", &st) == 0 && st.st_size > 1000, "nroff/groff manpage gt.1 exists and is populated");

    gt_gpg_set_cmd_hook(NULL);
}

int main(void)
{
    printf("====================================================\n");
    printf("  gt Test Suite - Key Management & Operations       \n");
    printf("====================================================\n");

    test_key_model();
    test_colon_parser();
    test_command_builder();
    test_cmd_bar_and_help();
    test_key_ops_integration();

    printf("\n====================================================\n");
    printf("  Test Summary: %d / %d tests passed (%.1f%%)\n",
           s_tests_passed, s_tests_run,
           s_tests_run > 0 ? (s_tests_passed * 100.0 / s_tests_run) : 0.0);
    printf("====================================================\n");

    return (s_tests_passed == s_tests_run) ? 0 : 1;
}
