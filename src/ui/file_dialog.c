/**
 * @file file_dialog.c
 * @brief Implementation of UEI-styled modal file chooser dialog.
 *
 * Implements directory scanning, pattern filtering with fnmatch, scrollable
 * UTF-8 column-aligned file list boxes, keyboard and mouse navigation, and
 * path resolution with strict per-row color pair restoration.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#define _GNU_SOURCE
#include "ui/file_dialog.h"
#include "ui/colors.h"
#include "ui/layout.h"
#include "ui/utf8_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fnmatch.h>
#include <curses.h>

#define MAX_ENTRIES 1024
#define DIALOG_WIDTH 68
#define DIALOG_HEIGHT 20

typedef struct {
    char name[256];
    bool is_dir;
} file_entry_t;

typedef enum {
    FOCUS_LIST = 0,
    FOCUS_INPUT = 1,
    FOCUS_BTN_OK = 2,
    FOCUS_BTN_CANCEL = 3
} dialog_focus_t;

static int entry_compare(const void *a, const void *b)
{
    const file_entry_t *ea = (const file_entry_t *)a;
    const file_entry_t *eb = (const file_entry_t *)b;

    /* Always put ".." at the top */
    if (strcmp(ea->name, "..") == 0) return -1;
    if (strcmp(eb->name, "..") == 0) return 1;

    /* Directories before files */
    if (ea->is_dir && !eb->is_dir) return -1;
    if (!ea->is_dir && eb->is_dir) return 1;

    return strcasecmp(ea->name, eb->name);
}

static int scan_directory(const char *dir_path, const char *pattern,
                          file_entry_t *entries, int max_entries)
{
    DIR *d = opendir(dir_path);
    if (!d) return 0;

    int count = 0;

    /* Always offer parent directory navigation if not root */
    if (strcmp(dir_path, "/") != 0) {
        snprintf(entries[count].name, sizeof(entries[count].name), "..");
        entries[count].is_dir = true;
        count++;
    }

    struct dirent *de;
    while ((de = readdir(d)) != NULL && count < max_entries) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
            continue;
        }

        /* Check if directory */
        char full_entry[1024];
        snprintf(full_entry, sizeof(full_entry), "%s/%s", dir_path, de->d_name);
        struct stat st;
        bool is_dir = (stat(full_entry, &st) == 0 && S_ISDIR(st.st_mode));

        /* If file, check glob pattern */
        if (!is_dir && pattern && pattern[0] != '\0' && strcmp(pattern, "*") != 0) {
            if (fnmatch(pattern, de->d_name, FNM_CASEFOLD) != 0) {
                continue;
            }
        }

        snprintf(entries[count].name, sizeof(entries[count].name), "%s", de->d_name);
        entries[count].is_dir = is_dir;
        count++;
    }

    closedir(d);

    /* Sort entries */
    if (count > 0) {
        qsort(entries, count, sizeof(file_entry_t), entry_compare);
    }

    return count;
}

/**
 * @brief Enter a subdirectory or parent '..' and reload filtered file entries.
 */
static void enter_directory(char *current_dir, size_t dir_cap,
                            const char *dir_name, const char *filter_pat,
                            file_entry_t *entries, int *entry_count,
                            int *selected_idx, int *scroll_offset)
{
    if (strcmp(dir_name, "..") == 0) {
        char *slash = strrchr(current_dir, '/');
        if (slash && slash != current_dir) {
            *slash = '\0';
        } else {
            snprintf(current_dir, dir_cap, "/");
        }
    } else {
        char next_dir[1024];
        if (strcmp(current_dir, "/") == 0) {
            snprintf(next_dir, sizeof(next_dir), "/%s", dir_name);
        } else {
            snprintf(next_dir, sizeof(next_dir), "%s/%s", current_dir, dir_name);
        }
        snprintf(current_dir, dir_cap, "%s", next_dir);
    }

    *entry_count   = scan_directory(current_dir, filter_pat, entries, MAX_ENTRIES);
    *selected_idx  = 0;
    *scroll_offset = 0;
}

/**
 * @brief Build final heap-allocated path string from current_dir + input_filename.
 */
static char *build_result_path(const char *current_dir, const char *input_filename)
{
    if (!input_filename || input_filename[0] == '\0') {
        return NULL;
    }

    char *result_path = (char *)malloc(1024);
    if (!result_path) {
        return NULL;
    }

    if (input_filename[0] == '/') {
        snprintf(result_path, 1024, "%s", input_filename);
    } else if (strcmp(current_dir, "/") == 0) {
        snprintf(result_path, 1024, "/%s", input_filename);
    } else {
        snprintf(result_path, 1024, "%s/%s", current_dir, input_filename);
    }
    return result_path;
}

char *gt_file_dialog_show(gt_file_dialog_mode_t mode,
                          const char *title,
                          const char *filter,
                          const char *default_name)
{
    char current_dir[1024];
    if (!getcwd(current_dir, sizeof(current_dir))) {
        snprintf(current_dir, sizeof(current_dir), ".");
    }

    char filter_pat[64];
    snprintf(filter_pat, sizeof(filter_pat), "%s", (filter && filter[0]) ? filter : "*");

    char input_filename[256];
    snprintf(input_filename, sizeof(input_filename), "%s", default_name ? default_name : "");

    file_entry_t entries[MAX_ENTRIES];
    int entry_count = scan_directory(current_dir, filter_pat, entries, MAX_ENTRIES);

    int selected_idx = 0;
    int scroll_offset = 0;
    dialog_focus_t focus = FOCUS_LIST;
    bool done = false;
    char *result_path = NULL;

    int term_cols, term_lines;
    getmaxyx(stdscr, term_lines, term_cols);

    int win_w = (term_cols < DIALOG_WIDTH) ? (term_cols - 2) : DIALOG_WIDTH;
    int win_h = (term_lines < DIALOG_HEIGHT) ? (term_lines - 2) : DIALOG_HEIGHT;
    int win_x = (term_cols - win_w) / 2;
    int win_y = (term_lines - win_h) / 2;

    int list_w = win_w - 6;
    int list_h = win_h - 10;
    if (list_h < 4) list_h = 4;

    while (!done) {
        /* 1. Render UEI-tema framed dialog (amber/gold active border, chalk-white title) */
        char title_str[128];
        snprintf(title_str, sizeof(title_str), " %s ",
                 title ? title : (mode == GT_FILE_DIALOG_OPEN ? "Open File" : "Save File"));
        ui_draw_framed_box(win_y, win_x, win_h, win_w, title_str, true);

        /* 2. Directory path and filter labels (right-justified & aligned on ':') */
        int colon_x = win_x + 12;
        int field_x = colon_x + 2;
        char path_display[1024];
        int max_path_w = win_w - (field_x - win_x) - 3;
        if ((int)strlen(current_dir) > max_path_w && max_path_w > 4) {
            snprintf(path_display, sizeof(path_display), "...%s",
                     current_dir + strlen(current_dir) - max_path_w + 3);
        } else {
            snprintf(path_display, sizeof(path_display), "%s", current_dir);
        }

        ui_draw_field_label(win_y + 1, colon_x, "Path");
        ui_draw_field_label(win_y + 2, colon_x, "Filter");
        attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        mvaddstr(win_y + 1, field_x, path_display);
        mvprintw(win_y + 2, field_x, "[%s]", filter_pat);

        /* 3. File list inner border (active amber when focused, forest-green otherwise) */
        int list_top  = win_y + 4;
        int list_left = win_x + 3;
        int list_border_attr = (focus == FOCUS_LIST)
                               ? (COLOR_PAIR(UI_COLOR_PAIR_BORDER_ACTIVE) | A_BOLD)
                               : COLOR_PAIR(UI_COLOR_PAIR_BORDER);

        attrset(list_border_attr);
        mvaddch(list_top - 1, list_left, ACS_ULCORNER);
        mvhline(list_top - 1, list_left + 1, ACS_HLINE, list_w - 2);
        mvaddch(list_top - 1, list_left + list_w - 1, ACS_URCORNER);

        for (int y = 0; y < list_h; y++) {
            mvaddch(list_top + y, list_left, ACS_VLINE);
            mvaddch(list_top + y, list_left + list_w - 1, ACS_VLINE);
        }

        mvaddch(list_top + list_h, list_left, ACS_LLCORNER);
        mvhline(list_top + list_h, list_left + 1, ACS_HLINE, list_w - 2);
        mvaddch(list_top + list_h, list_left + list_w - 1, ACS_LRCORNER);

        /*
         * 4. Render file list items.
         * Use explicit attrset() per row so switching to UI_COLOR_PAIR_MENU_SEL
         * on the selected bar never zeroes the color pair to COLOR_PAIR(0) on
         * rows below the selection bar!
         */
        for (int i = 0; i < list_h; i++) {
            int entry_idx = scroll_offset + i;
            int row_y = list_top + i;
            move(row_y, list_left + 1);

            if (entry_idx < entry_count) {
                file_entry_t *e = &entries[entry_idx];
                bool is_sel = (entry_idx == selected_idx);

                if (is_sel && focus == FOCUS_LIST) {
                    attrset(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
                } else if (is_sel) {
                    attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE) | A_BOLD);
                } else if (e->is_dir) {
                    attrset(COLOR_PAIR(UI_COLOR_PAIR_TITLE));
                } else {
                    attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
                }

                char line_buf[280];
                if (e->is_dir) {
                    snprintf(line_buf, sizeof(line_buf), " [%s]", e->name);
                } else {
                    snprintf(line_buf, sizeof(line_buf), "  %s", e->name);
                }

                char col_buf[512];
                gt_utf8_format_col(line_buf, list_w - 2, true, col_buf, sizeof(col_buf));
                addstr(col_buf);
            } else {
                attrset(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
                for (int x = 0; x < list_w - 2; x++) {
                    addch(' ');
                }
            }
        }

        /* 5. File name input field (right-justified label aligned on ':', distinct field bg) */
        int input_y = list_top + list_h + 1;
        ui_draw_field_label(input_y, colon_x, "File Name");

        int input_field_x = field_x;
        int input_field_w = win_w - (input_field_x - win_x) - 3;
        ui_draw_text_field(input_y, input_field_x, input_field_w,
                           input_filename, focus == FOCUS_INPUT, false);

        /* 6. Action Buttons ([ OK ] and [ Cancel ]) */
        int btn_y = input_y + 2;
        const char *ok_label = "[    OK    ]";
        const char *cancel_label = "[  Cancel  ]";
        int btn_ok_x = 0, btn_cancel_x = 0;

        ui_draw_ok_cancel_buttons(btn_y, win_x, win_w,
                                  ok_label, cancel_label,
                                  (focus == FOCUS_BTN_OK) ? 0
                                  : ((focus == FOCUS_BTN_CANCEL) ? 1 : -1),
                                  &btn_ok_x, &btn_cancel_x);

        attrset(COLOR_PAIR(UI_COLOR_PAIR_DEFAULT));
        refresh();

        /* 7. Process keyboard & mouse input */
        int ch = getch();

        if (ch == 27) {
            done = true;
            result_path = NULL;
            break;
        }

        if (ch == '\t') {
            focus = (dialog_focus_t)((focus + 1) % 4);
            continue;
        }

        if (ch == KEY_BTAB) {
            focus = (dialog_focus_t)((focus + 3) % 4);
            continue;
        }

        if (ch == KEY_MOUSE) {
            MEVENT mev;
            if (getmouse(&mev) == OK &&
                (mev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED))) {
                /* Click inside file list */
                if (mev.y >= list_top && mev.y < list_top + list_h &&
                    mev.x > list_left && mev.x < list_left + list_w - 1) {
                    int clicked = scroll_offset + (mev.y - list_top);
                    if (clicked >= 0 && clicked < entry_count) {
                        focus = FOCUS_LIST;
                        selected_idx = clicked;
                        file_entry_t *e = &entries[selected_idx];
                        if (!e->is_dir) {
                            snprintf(input_filename, sizeof(input_filename), "%s", e->name);
                        }
                        if (mev.bstate & BUTTON1_DOUBLE_CLICKED) {
                            if (e->is_dir) {
                                enter_directory(current_dir, sizeof(current_dir), e->name,
                                                filter_pat, entries, &entry_count,
                                                &selected_idx, &scroll_offset);
                            } else {
                                result_path = build_result_path(current_dir, input_filename);
                                done = true;
                            }
                        }
                    }
                    continue;
                }
                /* Click on filename input box */
                if (mev.y == input_y && mev.x >= input_field_x &&
                    mev.x < input_field_x + input_field_w) {
                    focus = FOCUS_INPUT;
                    continue;
                }
                /* Click on [ Open ] / [ Save ] button */
                if (mev.y == btn_y && mev.x >= btn_ok_x &&
                    mev.x < btn_ok_x + (int)strlen(ok_label)) {
                    if (input_filename[0] != '\0') {
                        result_path = build_result_path(current_dir, input_filename);
                        done = true;
                    }
                    continue;
                }
                /* Click on [ Cancel ] button */
                if (mev.y == btn_y && mev.x >= btn_cancel_x &&
                    mev.x < btn_cancel_x + (int)strlen(cancel_label)) {
                    result_path = NULL;
                    done = true;
                    continue;
                }
            }
            continue;
        }

        if (focus == FOCUS_LIST) {
            switch (ch) {
                case KEY_UP:
                    if (selected_idx > 0) {
                        selected_idx--;
                        if (selected_idx < scroll_offset) scroll_offset = selected_idx;
                    }
                    break;
                case KEY_DOWN:
                    if (selected_idx + 1 < entry_count) {
                        selected_idx++;
                        if (selected_idx >= scroll_offset + list_h) {
                            scroll_offset = selected_idx - list_h + 1;
                        }
                    }
                    break;
                case KEY_PPAGE:
                    selected_idx -= list_h;
                    if (selected_idx < 0) selected_idx = 0;
                    scroll_offset = selected_idx;
                    break;
                case KEY_NPAGE:
                    selected_idx += list_h;
                    if (selected_idx >= entry_count) selected_idx = entry_count - 1;
                    if (selected_idx < 0) selected_idx = 0;
                    scroll_offset = selected_idx - list_h + 1;
                    if (scroll_offset < 0) scroll_offset = 0;
                    break;
                case KEY_HOME:
                    selected_idx = 0;
                    scroll_offset = 0;
                    break;
                case KEY_END:
                    if (entry_count > 0) {
                        selected_idx = entry_count - 1;
                        scroll_offset = selected_idx - list_h + 1;
                        if (scroll_offset < 0) scroll_offset = 0;
                    }
                    break;
                case '\n':
                case KEY_ENTER:
                    if (selected_idx >= 0 && selected_idx < entry_count) {
                        file_entry_t *e = &entries[selected_idx];
                        if (e->is_dir) {
                            enter_directory(current_dir, sizeof(current_dir), e->name,
                                            filter_pat, entries, &entry_count,
                                            &selected_idx, &scroll_offset);
                        } else {
                            snprintf(input_filename, sizeof(input_filename), "%s", e->name);
                            focus = FOCUS_BTN_OK;
                        }
                    }
                    break;
                default:
                    break;
            }
        } else if (focus == FOCUS_INPUT) {
            if (ch == '\n' || ch == KEY_ENTER) {
                focus = FOCUS_BTN_OK;
            } else if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
                size_t len = strlen(input_filename);
                if (len > 0) input_filename[len - 1] = '\0';
            } else if (ch >= 32 && ch <= 126) {
                size_t len = strlen(input_filename);
                if (len + 1 < sizeof(input_filename)) {
                    input_filename[len] = (char)ch;
                    input_filename[len + 1] = '\0';
                }
            }
        } else if (focus == FOCUS_BTN_OK) {
            if (ch == KEY_RIGHT) {
                focus = FOCUS_BTN_CANCEL;
            } else if (ch == KEY_UP) {
                focus = FOCUS_INPUT;
            } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                if (input_filename[0] != '\0') {
                    result_path = build_result_path(current_dir, input_filename);
                    done = true;
                }
            }
        } else if (focus == FOCUS_BTN_CANCEL) {
            if (ch == KEY_LEFT) {
                focus = FOCUS_BTN_OK;
            } else if (ch == KEY_UP) {
                focus = FOCUS_INPUT;
            } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
                done = true;
                result_path = NULL;
            }
        }
    }

    return result_path;
}
