/*
 * Wii Channel Creator - Wii-side project and SD/USB browser.
 * Original Wii-inspired interface built with GRRLIB; no WiiXplorer artwork
 * or Nintendo assets are redistributed.
 */
#include <grrlib.h>
#include <fat.h>
#include <wiiuse/wpad.h>
#include <ogc/system.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

#define MAX_ITEMS 160
#define PATH_SIZE 512
#define ROW_H 27
#define LIST_TOP 158
#define LIST_BOTTOM 414
#define VISIBLE_ROWS ((LIST_BOTTOM-LIST_TOP)/ROW_H)

typedef struct {
    char name[256];
    char path[PATH_SIZE];
    bool is_dir;
    bool is_project;
    bool is_homebrew;
} BrowserEntry;

static BrowserEntry entries[MAX_ITEMS];
static int entry_count = 0;
static int selected = 0;
static int scroll_offset = 0;
static char current_path[PATH_SIZE] = "sd:/";
static char device_name[16] = "SD CARD";
static char status_text[128] = "Ready";
static int active_tab = 0;
static bool show_hidden = false;
static bool preview_active = false;
static GRRLIB_texImg *preview_texture = NULL;
static char preview_path[PATH_SIZE] = "";

static const u32 C_BG       = RGBA(232, 245, 251, 255);
static const u32 C_NAVY     = RGBA(8, 67, 108, 255);
static const u32 C_BLUE     = RGBA(24, 137, 198, 255);
static const u32 C_PALE     = RGBA(214, 237, 249, 255);
static const u32 C_WHITE    = RGBA(255, 255, 255, 255);
static const u32 C_TEXT     = RGBA(34, 67, 88, 255);
static const u32 C_MUTED    = RGBA(91, 123, 142, 255);
static const u32 C_BORDER   = RGBA(174, 211, 230, 255);
static const u32 C_SELECT   = RGBA(194, 229, 246, 255);
static const u32 C_GREEN    = RGBA(43, 139, 102, 255);

static bool has_suffix(const char *name, const char *suffix) {
    size_t a = strlen(name), b = strlen(suffix);
    if (b > a) return false;
    return strcasecmp(name + a - b, suffix) == 0;
}

static bool has_file(const char *folder, const char *name) {
    char p[PATH_SIZE];
    struct stat st;
    snprintf(p, sizeof(p), "%s%s%s", folder,
             folder[strlen(folder)-1] == '/' ? "" : "/", name);
    return stat(p, &st) == 0 && !S_ISDIR(st.st_mode);
}

static int compare_entries(const void *aa, const void *bb) {
    const BrowserEntry *a = (const BrowserEntry *)aa;
    const BrowserEntry *b = (const BrowserEntry *)bb;
    if (a->is_dir != b->is_dir) return a->is_dir ? -1 : 1;
    return strcasecmp(a->name, b->name);
}

static void scan_directory(void) {
    DIR *dir;
    struct dirent *de;
    struct stat st;
    entry_count = selected = scroll_offset = 0;
    dir = opendir(current_path);
    if (!dir) {
        snprintf(status_text, sizeof(status_text), "Cannot open %s", current_path);
        return;
    }
    while ((de = readdir(dir)) != NULL && entry_count < MAX_ITEMS) {
        BrowserEntry *item;
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (!show_hidden && de->d_name[0] == '.') continue;
        item = &entries[entry_count];
        memset(item, 0, sizeof(*item));
        snprintf(item->name, sizeof(item->name), "%s", de->d_name);
        snprintf(item->path, sizeof(item->path), "%s%s%s", current_path,
                 current_path[strlen(current_path)-1] == '/' ? "" : "/", de->d_name);
        item->is_dir = stat(item->path, &st) == 0 && S_ISDIR(st.st_mode);
        if (item->is_dir) {
            item->is_project = has_file(item->path, "project.json");
            item->is_homebrew = has_file(item->path, "boot.dol");
        }
        entry_count++;
    }
    closedir(dir);
    qsort(entries, entry_count, sizeof(BrowserEntry), compare_entries);
    snprintf(status_text, sizeof(status_text), "%d items", entry_count);
}

static void go_up(void) {
    size_t len = strlen(current_path);
    char *last;
    if (!strcmp(current_path, "sd:/") || !strcmp(current_path, "usb:/")) return;
    while (len > 4 && current_path[len-1] == '/') current_path[--len] = 0;
    last = strrchr(current_path, '/');
    if (last && last >= current_path + 4) last[1] = 0;
    else snprintf(current_path, sizeof(current_path), "%s:/", current_path[0] == 's' ? "sd" : "usb");
    scan_directory();
}

static void switch_device(void) {
    if (!strncmp(current_path, "sd:/", 4)) {
        snprintf(current_path, sizeof(current_path), "usb:/");
        snprintf(device_name, sizeof(device_name), "USB DRIVE");
    } else {
        snprintf(current_path, sizeof(current_path), "sd:/");
        snprintf(device_name, sizeof(device_name), "SD CARD");
    }
    scan_directory();
}

static void enter_selected(void) {
    if (entry_count <= 0) return;
    if (entries[selected].is_dir) {
        snprintf(current_path, sizeof(current_path), "%s", entries[selected].path);
        if (strstr(current_path, "/apps") || strstr(current_path, "apps/"))
            snprintf(status_text, sizeof(status_text), "Homebrew app folder");
        else if (entries[selected].is_project)
            snprintf(status_text, sizeof(status_text), "Prepared media project");
        else
            snprintf(status_text, sizeof(status_text), "Opened folder");
        scan_directory();
    } else if (has_suffix(entries[selected].name, ".png")) {
        if (preview_texture) {
            GRRLIB_FreeTexture(preview_texture);
            preview_texture = NULL;
        }
        preview_texture = GRRLIB_LoadTextureFromFile(entries[selected].path);
        if (preview_texture) {
            preview_active = true;
            snprintf(preview_path, sizeof(preview_path), "%s", entries[selected].path);
            snprintf(status_text, sizeof(status_text), "Image preview");
        } else {
            snprintf(status_text, sizeof(status_text), "Could not load PNG preview");
        }
    } else if (has_suffix(entries[selected].name, ".wav")) {
        snprintf(status_text, sizeof(status_text), "WAV selected - audio preview is not available yet");
    } else if (has_suffix(entries[selected].name, ".dol") || has_suffix(entries[selected].name, ".elf")) {
        snprintf(status_text, sizeof(status_text), "Executable selected - launching is not enabled yet");
    } else {
        snprintf(status_text, sizeof(status_text), "Selected: %.100s", entries[selected].name);
    }
}

static void draw_text(int x, int y, unsigned size, u32 color, const char *text) {
    GRRLIB_PrintfSystemFont(x, y, text, size, color);
}

static void draw_button(int x, int y, int w, const char *label, bool active) {
    GRRLIB_Rectangle(x, y, w, 30, active ? C_BLUE : C_WHITE, 1);
    GRRLIB_Rectangle(x, y, w, 30, C_BORDER, 0);
    draw_text(x + 12, y + 8, 14, active ? C_WHITE : C_NAVY, label);
}

static void draw_ui(void) {
    int i, end;
    GRRLIB_FillScreen(C_BG);

    /* Header and Wii-inspired navigation bar. */
    GRRLIB_Rectangle(0, 0, 640, 70, C_WHITE, 1);
    GRRLIB_Rectangle(0, 68, 640, 3, C_BLUE, 1);
    draw_text(24, 17, 23, C_NAVY, "Wii Channel Creator");
    draw_text(25, 44, 11, C_MUTED, "PROJECT BROWSER");
    draw_button(430, 18, 82, "BROWSE", active_tab == 0);
    draw_button(520, 18, 96, "ABOUT", active_tab == 1);

    if (preview_active && preview_texture) {
        f32 scale_x = 520.0f / preview_texture->w;
        f32 scale_y = 265.0f / preview_texture->h;
        f32 scale = scale_x < scale_y ? scale_x : scale_y;
        f32 draw_w = preview_texture->w * scale;
        f32 draw_h = preview_texture->h * scale;
        GRRLIB_Rectangle(22, 91, 596, 324, C_WHITE, 1);
        GRRLIB_Rectangle(22, 91, 596, 324, C_BORDER, 0);
        draw_text(38, 103, 15, C_NAVY, "Image preview");
        draw_text(38, 126, 10, C_MUTED, preview_path);
        GRRLIB_DrawImg((640.0f-draw_w)/2.0f, 150.0f+(265.0f-draw_h)/2.0f,
                       preview_texture, 0, scale, scale, C_WHITE);
    } else if (active_tab == 1) {
        GRRLIB_Rectangle(22, 94, 596, 300, C_WHITE, 1);
        GRRLIB_Rectangle(22, 94, 596, 300, C_BORDER, 0);
        draw_text(45, 119, 19, C_NAVY, "About this application");
        draw_text(45, 158, 13, C_TEXT, "Browse SD and USB storage for channel media projects.");
        draw_text(45, 184, 13, C_TEXT, "Project folders are identified by their project.json manifest.");
        draw_text(45, 210, 13, C_TEXT, "Homebrew folders are identified by their boot.dol file.");
        draw_text(45, 252, 13, C_TEXT, "This build does not install WADs or write to Wii NAND.");
        draw_text(45, 278, 13, C_TEXT, "DOL launching and WAD authoring are not enabled yet.");
        draw_text(45, 336, 12, C_MUTED, "Interface is original and Wii-inspired; no WiiXplorer art is bundled.");
    } else {
        GRRLIB_Rectangle(22, 91, 596, 48, C_WHITE, 1);
        GRRLIB_Rectangle(22, 91, 596, 48, C_BORDER, 0);
        draw_text(36, 101, 13, C_NAVY, device_name);
        draw_text(36, 119, 11, C_MUTED, current_path);
        draw_text(470, 106, 12, C_BLUE, "A  OPEN");
        draw_text(548, 106, 12, C_BLUE, "B  BACK");

        GRRLIB_Rectangle(22, 149, 596, 266, C_WHITE, 1);
        GRRLIB_Rectangle(22, 149, 596, 266, C_BORDER, 0);
        end = scroll_offset + VISIBLE_ROWS;
        if (end > entry_count) end = entry_count;
        for (i = scroll_offset; i < end; i++) {
            int y = LIST_TOP + (i-scroll_offset)*ROW_H;
            if (i == selected) {
                GRRLIB_Rectangle(27, y, 586, ROW_H-1, C_SELECT, 1);
                GRRLIB_Rectangle(27, y, 4, ROW_H-1, C_BLUE, 1);
            }
            if (entries[i].is_dir) {
                GRRLIB_Rectangle(43, y+7, 17, 12, RGBA(241,190,78,255), 1);
                GRRLIB_Rectangle(43, y+5, 9, 4, RGBA(241,190,78,255), 1);
            } else {
                GRRLIB_Rectangle(45, y+5, 13, 17, C_PALE, 1);
                GRRLIB_Rectangle(45, y+5, 13, 17, C_BORDER, 0);
            }
            draw_text(70, y+6, 13, C_TEXT, entries[i].name);
            if (entries[i].is_project) draw_text(492, y+7, 10, C_GREEN, "PROJECT");
            else if (entries[i].is_homebrew) draw_text(500, y+7, 10, C_BLUE, "APP");
        }
        if (entry_count == 0) draw_text(45, 174, 14, C_MUTED, "This folder is empty or unavailable.");
        if (entry_count > VISIBLE_ROWS) {
            int bar_h = 235 * VISIBLE_ROWS / entry_count;
            int bar_y = 158 + (235-bar_h) * scroll_offset / (entry_count-VISIBLE_ROWS);
            GRRLIB_Rectangle(610, 158, 3, 235, C_PALE, 1);
            GRRLIB_Rectangle(609, bar_y, 5, bar_h, C_BLUE, 1);
        }
    }

    GRRLIB_Rectangle(0, 430, 640, 50, C_WHITE, 1);
    GRRLIB_Rectangle(0, 430, 640, 2, C_BORDER, 1);
    draw_text(24, 444, 12, C_MUTED, status_text);
    draw_text(24, 463, 10, C_MUTED, preview_active ? "B Close preview   HOME Exit" : "D-PAD Navigate   A Select   B Back   1 Switch SD/USB   HOME Exit");

    /* Wiimote pointer. */
    WPADData *wd = WPAD_Data(0);
    if (wd && wd->ir.valid) {
        GRRLIB_Circle(wd->ir.x, wd->ir.y, 7, RGBA(255,255,255,220), 1);
        GRRLIB_Circle(wd->ir.x, wd->ir.y, 4, C_BLUE, 1);
    }
    GRRLIB_Render();
}

static void pointer_action(float x, float y) {
    int row;
    if (y >= 18 && y <= 48 && x >= 430 && x <= 616) {
        active_tab = (x >= 520) ? 1 : 0;
        return;
    }
    if (active_tab == 1) return;
    if (y >= LIST_TOP && y < LIST_BOTTOM) {
        row = (int)((y - LIST_TOP) / ROW_H) + scroll_offset;
        if (row >= 0 && row < entry_count) {
            selected = row;
            enter_selected();
        }
    }
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    if (GRRLIB_Init() < 0) return 1;
    WPAD_Init();
    WPAD_SetDataFormat(WPAD_CHAN_0, WPAD_FMT_BTNS_ACC_IR);
    WPAD_SetVRes(WPAD_CHAN_0, 640, 480);

    if (!fatInitDefault()) {
        snprintf(status_text, sizeof(status_text), "Storage init failed. Check FAT32 SD/USB.");
    } else {
        scan_directory();
        if (entry_count == 0) {
            snprintf(current_path, sizeof(current_path), "usb:/");
            snprintf(device_name, sizeof(device_name), "USB DRIVE");
            scan_directory();
        }
    }

    while (SYS_MainLoop()) {
        WPAD_ScanPads();
        u32 down = WPAD_ButtonsDown(0);
        WPADData *wd = WPAD_Data(0);

        if (down & WPAD_BUTTON_HOME) break;
        if (down & WPAD_BUTTON_1) switch_device();
        if (down & WPAD_BUTTON_B) {
            if (preview_active) {
                preview_active = false;
                if (preview_texture) {
                    GRRLIB_FreeTexture(preview_texture);
                    preview_texture = NULL;
                }
            } else if (active_tab == 1) active_tab = 0;
            else if (!strcmp(current_path, "sd:/") || !strcmp(current_path, "usb:/")) switch_device();
            else go_up();
        }
        if (preview_active) {
            /* Preview is modal; B closes it. */
        } else if (active_tab == 0) {
            if ((down & WPAD_BUTTON_UP) && selected > 0) selected--;
            if ((down & WPAD_BUTTON_DOWN) && selected + 1 < entry_count) selected++;
            if (selected < scroll_offset) scroll_offset = selected;
            if (selected >= scroll_offset + VISIBLE_ROWS) scroll_offset = selected - VISIBLE_ROWS + 1;
            if (wd && wd->ir.valid && (down & WPAD_BUTTON_A)) {
                pointer_action(wd->ir.x, wd->ir.y);
            } else if (down & WPAD_BUTTON_A) {
                enter_selected();
            }
            if (down & WPAD_BUTTON_PLUS) {
                show_hidden = !show_hidden;
                scan_directory();
            }
            if (down & WPAD_BUTTON_MINUS) {
                if (current_path[0] == 's') snprintf(current_path, sizeof(current_path), "sd:/apps");
                else snprintf(current_path, sizeof(current_path), "usb:/apps");
                scan_directory();
            }
        } else if (down & WPAD_BUTTON_A) active_tab = 0;

        draw_ui();
    }

    if (preview_texture) GRRLIB_FreeTexture(preview_texture);
    GRRLIB_Exit();
    return 0;
}
