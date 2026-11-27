/**
 * @file file_dialog.c
 * @brief Implementation of Borland-style modal file chooser dialog.
 *
 * Implements directory scanning, pattern filtering with fnmatch, scrollable
 * file list boxes, keyboard focus management, and path resolution.
 *
 * @author Anders Sikvall
 * @date 2026-11-27
 */

#define _GNU_SOURCE
#include "ui/file_dialog.h"
#include "ui/colors.h"
#include "ui/layout.h"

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

static int scan_directory(const char *dir_path, const char *pattern, file_entry_t *entries, int max_entries)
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
        /* Render dialog backdrop */
        attron(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        for (int y = 0; y < win_h; y++) {
            move(win_y + y, win_x);
            for (int x = 0; x < win_w; x++) {
                addch(' ');
            }
        }

        /* Draw frame */
        move(win_y, win_x);
        addch(ACS_ULCORNER);
        for (int i = 0; i < win_w - 2; i++) addch(ACS_HLINE);
        addch(ACS_URCORNER);

        for (int y = 1; y < win_h - 1; y++) {
            mvaddch(win_y + y, win_x, ACS_VLINE);
            mvaddch(win_y + y, win_x + win_w - 1, ACS_VLINE);
        }

        move(win_y + win_h - 1, win_x);
        addch(ACS_LLCORNER);
        for (int i = 0; i < win_w - 2; i++) addch(ACS_HLINE);
        addch(ACS_LRCORNER);

        /* Dialog title */
        char title_str[128];
        snprintf(title_str, sizeof(title_str), " %s ", title ? title : (mode == GT_FILE_DIALOG_OPEN ? "Open File" : "Save File"));
        int title_x = win_x + (win_w - (int)strlen(title_str)) / 2;
        attron(A_BOLD);
        mvaddstr(win_y, title_x, title_str);
        attroff(A_BOLD);

        /* Directory path line */
        char path_display[1024];
        int max_path_w = win_w - 16;
        if ((int)strlen(current_dir) > max_path_w && max_path_w > 4) {
            snprintf(path_display, sizeof(path_display), "...%s", current_dir + strlen(current_dir) - max_path_w + 3);
        } else {
            snprintf(path_display, sizeof(path_display), "%s", current_dir);
        }
        mvprintw(win_y + 1, win_x + 2, "Path: %s", path_display);

        /* Filter line */
        mvprintw(win_y + 2, win_x + 2, "Filter: [%s]", filter_pat);

        /* List border */
        int list_top = win_y + 4;
        int list_left = win_x + 3;

        move(list_top - 1, list_left);
        addch(ACS_ULCORNER);
        for (int i = 0; i < list_w - 2; i++) addch(ACS_HLINE);
        addch(ACS_URCORNER);

        for (int y = 0; y < list_h; y++) {
            mvaddch(list_top + y, list_left, ACS_VLINE);
            mvaddch(list_top + y, list_left + list_w - 1, ACS_VLINE);
        }

        move(list_top + list_h, list_left);
        addch(ACS_LLCORNER);
        for (int i = 0; i < list_w - 2; i++) addch(ACS_HLINE);
        addch(ACS_LRCORNER);

        /* Render file list items */
        for (int i = 0; i < list_h; i++) {
            int entry_idx = scroll_offset + i;
            int row_y = list_top + i;
            move(row_y, list_left + 1);

            if (entry_idx < entry_count) {
                file_entry_t *e = &entries[entry_idx];
                bool is_sel = (entry_idx == selected_idx);

                if (is_sel && focus == FOCUS_LIST) {
                    attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
                } else if (is_sel) {
                    attron(A_REVERSE);
                }

                char line_buf[256];
                if (e->is_dir) {
                    snprintf(line_buf, sizeof(line_buf), " [%s]", e->name);
                } else {
                    snprintf(line_buf, sizeof(line_buf), "  %s", e->name);
                }

                printw("%-*.*s", list_w - 2, list_w - 2, line_buf);

                if (is_sel && focus == FOCUS_LIST) {
                    attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
                } else if (is_sel) {
                    attroff(A_REVERSE);
                }
            } else {
                for (int x = 0; x < list_w - 2; x++) addch(' ');
            }
        }

        /* File name input field */
        int input_y = list_top + list_h + 1;
        mvprintw(input_y, win_x + 2, "File Name: ");
        int input_field_x = win_x + 13;
        int input_field_w = win_w - 16;

        if (focus == FOCUS_INPUT) {
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL));
        } else {
            attron(A_UNDERLINE);
        }
        move(input_y, input_field_x);
        printw("%-*.*s", input_field_w, input_field_w, input_filename);
        if (focus == FOCUS_INPUT) {
            attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL));
        } else {
            attroff(A_UNDERLINE);
        }

        /* Buttons */
        int btn_y = input_y + 2;
        const char *ok_label = (mode == GT_FILE_DIALOG_OPEN) ? "[ Open ]" : "[ Save ]";
        const char *cancel_label = "[ Cancel ]";

        int btn_ok_x = win_x + win_w / 2 - 14;
        int btn_cancel_x = win_x + win_w / 2 + 2;

        /* OK Button */
        move(btn_y, btn_ok_x);
        if (focus == FOCUS_BTN_OK) {
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
            addstr(ok_label);
            attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
        } else {
            addstr(ok_label);
        }

        /* Cancel Button */
        move(btn_y, btn_cancel_x);
        if (focus == FOCUS_BTN_CANCEL) {
            attron(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
            addstr(cancel_label);
            attroff(COLOR_PAIR(UI_COLOR_PAIR_MENU_SEL) | A_BOLD);
        } else {
            addstr(cancel_label);
        }

        attroff(COLOR_PAIR(UI_COLOR_PAIR_WINDOW));
        refresh();

        /* Process user input */
        int ch = getch();

        if (ch == 27) {
            /* Esc: Cancel */
            done = true;
            result_path = NULL;
            break;
        }

        if (ch == '\t') {
            /* Tab: Cycle focus */
            focus = (focus + 1) % 4;
            continue;
        }

        if (ch == KEY_BTAB) {
            /* Shift-Tab */
            focus = (focus + 3) % 4;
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
                case '\n':
                case KEY_ENTER:
                    if (selected_idx >= 0 && selected_idx < entry_count) {
                        file_entry_t *e = &entries[selected_idx];
                        if (e->is_dir) {
                            /* Navigate directory */
                            char next_dir[1024];
                            if (strcmp(e->name, "..") == 0) {
                                char *slash = strrchr(current_dir, '/');
                                if (slash && slash != current_dir) {
                                    *slash = '\0';
                                } else {
                                    snprintf(current_dir, sizeof(current_dir), "/");
                                }
                            } else {
                                if (strcmp(current_dir, "/") == 0) {
                                    snprintf(next_dir, sizeof(next_dir), "/%s", e->name);
                                } else {
                                    snprintf(next_dir, sizeof(next_dir), "%s/%s", current_dir, e->name);
                                }
                                snprintf(current_dir, sizeof(current_dir), "%s", next_dir);
                            }
                            entry_count = scan_directory(current_dir, filter_pat, entries, MAX_ENTRIES);
                            selected_idx = 0;
                            scroll_offset = 0;
                        } else {
                            /* Select file and populate filename */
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
            if (ch == '\n' || ch == KEY_ENTER) {
                if (input_filename[0] != '\0') {
                    result_path = (char *)malloc(1024);
                    if (result_path) {
                        if (input_filename[0] == '/') {
                            snprintf(result_path, 1024, "%s", input_filename);
                        } else if (strcmp(current_dir, "/") == 0) {
                            snprintf(result_path, 1024, "/%s", input_filename);
                        } else {
                            snprintf(result_path, 1024, "%s/%s", current_dir, input_filename);
                        }
                    }
                    done = true;
                }
            }
        } else if (focus == FOCUS_BTN_CANCEL) {
            if (ch == '\n' || ch == KEY_ENTER) {
                done = true;
                result_path = NULL;
            }
        }
    }

    return result_path;
}
