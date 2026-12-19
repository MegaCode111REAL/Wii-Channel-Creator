/*
 * Wii Channel Creator - graphical forwarder target selector.
 * Browses sd:/apps/ and usb1:/apps/ for boot.dol / boot.elf targets.
 */
#include <grrlib.h>
#include <fat.h>
#include <malloc.h>
#include "wad.h"
#include "wii_wad.h"
#include "vwii_wad.h"
#include "homemenu_top_png.h"
#include "homemenu_top_over_png.h"
#include "homemenu_bottom_png.h"
#include "homemenu_bottom_over_png.h"
#include "homemenu_button_png.h"
#include "homemenu_close_png.h"
#include "wiimote_png.h"
#include "battery_png.h"
#include "battery_bar_png.h"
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
static char selected_target[PATH_SIZE] = "";
static char selected_target_name[128] = "";
static bool target_selected = false;
static bool creation_mode = false;
static int console_target = -1; /* -1 unknown, 0 Wii, 1 vWii */
static char generated_title_id[5] = "";
static char wad_status[192] = "Choose a console target, then press A to create the WAD.";
static char preview_path[PATH_SIZE] = "";
static int detail_mode = 0; /* 1 = Homebrew app, 2 = prepared project */
static char detail_path[PATH_SIZE] = "";
static char detail_title[128] = "";
static char detail_line1[192] = "";
static char detail_line2[192] = "";
static char detail_line3[192] = "";
static char detail_line4[192] = "";

/* WiiXplorer-style HOME overlay, ported to this GRRLIB application. */
static bool home_menu_open = false;
static int home_menu_page = 0; /* 0 = main, 1 = Wii Menu confirmation, 2 = shutdown confirmation */
static int home_menu_selection = 0;

static GRRLIB_texImg *hm_top = NULL, *hm_top_over = NULL;
static GRRLIB_texImg *hm_bottom = NULL, *hm_bottom_over = NULL;
static GRRLIB_texImg *hm_button = NULL, *hm_close = NULL, *hm_wiimote = NULL;
static GRRLIB_texImg *hm_battery = NULL, *hm_battery_bar = NULL;

static const u32 C_BG       = RGBA(218, 239, 250, 255);
static const u32 C_NAVY     = RGBA(0, 75, 125, 255);
static const u32 C_BLUE     = RGBA(0, 139, 205, 255);
static const u32 C_PALE     = RGBA(232, 247, 253, 255);
static const u32 C_WHITE    = RGBA(255, 255, 255, 255);
static const u32 C_TEXT     = RGBA(34, 67, 88, 255);
static const u32 C_MUTED    = RGBA(91, 123, 142, 255);
static const u32 C_BORDER   = RGBA(160, 207, 231, 255);
static const u32 C_SELECT   = RGBA(213, 239, 251, 255);
static const u32 C_GREEN    = RGBA(43, 139, 102, 255);

static int detect_console_target(void) {
    if (*(vu32 *)0xCD800064 != 0xFFFFFFFF) return -1;
    return ((*(vu32 *)0xCD8005A0 >> 16) == 0xCAFE) ? 1 : 0;
}

static void make_title_id(const char *path, int variant, char id[5]) {
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    u32 hash = 2166136261u + (u32)variant;
    for (const char *p = path; *p; ++p)
        hash = (hash ^ (u32)tolower((unsigned char)*p)) * 16777619u;
    id[0] = 'E';
    for (int i = 1; i < 4; ++i) { id[i] = alphabet[hash % 36]; hash /= 36; }
    id[4] = 0;
}

static bool write_output(const char *path, const u8 *data, u32 size) {
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    bool ok = fwrite(data, 1, size, file) == size;
    if (fclose(file) != 0) ok = false;
    if (!ok) remove(path);
    return ok;
}

static const char *create_forwarder_wad(void) {
    if (!target_selected || !selected_target[0]) return "Select a Homebrew app first.";
    if (console_target < 0) return "Console type is unknown. Press 1 to choose Wii or vWii.";
    const u8 *template_data = console_target ? vwii_wad : wii_wad;
    u32 template_size = console_target ? vwii_wad_size : wii_wad_size;
    u8 *wad = memalign(32, template_size);
    if (!wad) return "Not enough memory for the WAD template.";
    memcpy(wad, template_data, template_size);
    make_title_id(selected_target, console_target, generated_title_id);
    const char *error = wad_retarget(wad, template_size, selected_target, generated_title_id);
    if (error) { free(wad); return error; }

    char folder[32] = "sd:/wad";
    char output[PATH_SIZE];
    mkdir(folder, 0777);
    snprintf(output, sizeof(output), "%s/WCC-%s%s.wad", folder, generated_title_id,
             console_target ? "-vWii" : "");
    if (!write_output(output, wad, template_size)) {
        snprintf(folder, sizeof(folder), "usb:/wad");
        mkdir(folder, 0777);
        snprintf(output, sizeof(output), "%s/WCC-%s%s.wad", folder, generated_title_id,
                 console_target ? "-vWii" : "");
        if (!write_output(output, wad, template_size)) {
            free(wad);
            return "Could not write to sd:/wad or usb:/wad.";
        }
    }
    free(wad);
    snprintf(wad_status, sizeof(wad_status), "Created %s", output);
    return NULL;
}

static bool has_suffix(const char *name, const char *suffix) {
    size_t a = strlen(name), b = strlen(suffix);
    if (b > a) return false;
    return strcasecmp(name + a - b, suffix) == 0;
}

static void read_xml_tag(const char *path, const char *tag, char *out, size_t out_size) {
    FILE *file = fopen(path, "r");
    char line[512], open_tag[64], close_tag[64];
    snprintf(out, out_size, "Not specified");
    if (!file || out_size == 0) {
        if (file) fclose(file);
        return;
    }
    snprintf(open_tag, sizeof(open_tag), "<%s>", tag);
    snprintf(close_tag, sizeof(close_tag), "</%s>", tag);
    while (fgets(line, sizeof(line), file)) {
        char *start = strstr(line, open_tag);
        if (start) {
            char *end;
            start += strlen(open_tag);
            end = strstr(start, close_tag);
            if (end) {
                size_t n = (size_t)(end - start);
                if (n >= out_size) n = out_size - 1;
                memcpy(out, start, n);
                out[n] = 0;
                while (n > 0 && (out[n-1] == '\r' || out[n-1] == '\n' || out[n-1] == ' ')) out[--n] = 0;
                fclose(file);
                return;
            }
        }
    }
    fclose(file);
}

static void read_json_string(const char *path, const char *key, char *out, size_t out_size) {
    FILE *file = fopen(path, "r");
    char line[512], key_text[96];
    if (out_size == 0) {
        if (file) fclose(file);
        return;
    }
    snprintf(out, out_size, "Not specified");
    if (!file) return;
    snprintf(key_text, sizeof(key_text), "\"%s\"", key);
    while (fgets(line, sizeof(line), file)) {
        char *value = strstr(line, key_text);
        if (value) {
            char *start = strchr(value, ':');
            if (!start) continue;
            start++;
            while (*start == ' ' || *start == '\t' || *start == '"') start++;
            char *end = start;
            while (*end && *end != '"' && *end != ',' && *end != '\n' && *end != '\r') end++;
            size_t n = (size_t)(end - start);
            if (n >= out_size) n = out_size - 1;
            memcpy(out, start, n);
            out[n] = 0;
            fclose(file);
            return;
        }
    }
    fclose(file);
}

static void open_folder_details(const BrowserEntry *entry) {
    detail_mode = entry->is_homebrew ? 1 : 2;
    snprintf(detail_path, sizeof(detail_path), "%s", entry->path);
    snprintf(detail_title, sizeof(detail_title), "%s", entry->name);
    if (detail_mode == 1) {
        char meta_path[PATH_SIZE];
        snprintf(meta_path, sizeof(meta_path), "%s/meta.xml", entry->path);
        read_xml_tag(meta_path, "coder", detail_line1, sizeof(detail_line1));
        read_xml_tag(meta_path, "version", detail_line2, sizeof(detail_line2));
        read_xml_tag(meta_path, "short_description", detail_line3, sizeof(detail_line3));
        read_xml_tag(meta_path, "long_description", detail_line4, sizeof(detail_line4));
    } else {
        char manifest_path[PATH_SIZE];
        snprintf(manifest_path, sizeof(manifest_path), "%s/project.json", entry->path);
        read_json_string(manifest_path, "project_name", detail_line1, sizeof(detail_line1));
        read_json_string(manifest_path, "created_utc", detail_line2, sizeof(detail_line2));
        read_json_string(manifest_path, "status", detail_line3, sizeof(detail_line3));
        snprintf(detail_line4, sizeof(detail_line4), "Open this folder to browse its prepared assets.");
    }
}

static const char *forwarder_relative_path(const char *full_path) {
    if (!strncmp(full_path, "sd:/", 4)) return full_path + 3;
    if (!strncmp(full_path, "usb1:/", 6)) return full_path + 5;
    if (!strncmp(full_path, "usb:/", 5)) return full_path + 4;
    return full_path;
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
            item->is_homebrew = has_file(item->path, "boot.dol") || has_file(item->path, "boot.elf");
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
    if (!strcmp(current_path, "sd:/") || !strcmp(current_path, "usb:/") || !strcmp(current_path, "usb1:/") || !strcmp(current_path, "sd:/apps/") || !strcmp(current_path, "usb1:/apps/")) return;
    while (len > 4 && current_path[len-1] == '/') current_path[--len] = 0;
    last = strrchr(current_path, '/');
    if (last && last >= current_path + 4) last[1] = 0;
    else snprintf(current_path, sizeof(current_path), "%s:/", current_path[0] == 's' ? "sd" : "usb");
    scan_directory();
}

static void switch_device(void) {
    if (!strncmp(current_path, "sd:/", 4)) {
        snprintf(current_path, sizeof(current_path), "usb1:/apps/");
        DIR *probe = opendir(current_path);
        if (probe) closedir(probe);
        else snprintf(current_path, sizeof(current_path), "usb:/apps/");
        snprintf(device_name, sizeof(device_name), "USB APPS");
    } else {
        snprintf(current_path, sizeof(current_path), "sd:/apps/");
        snprintf(device_name, sizeof(device_name), "SD APPS");
    }
    scan_directory();
}

static void enter_selected(void) {
    if (entry_count <= 0) return;
    if (entries[selected].is_dir) {
        if (entries[selected].is_homebrew || entries[selected].is_project) {
            open_folder_details(&entries[selected]);
            snprintf(status_text, sizeof(status_text), "%s details", entries[selected].is_homebrew ? "Homebrew app" : "Project");
            return;
        }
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

static void draw_wrapped_text(int x, int y, unsigned size, u32 color,
                              const char *text, int max_chars, int max_lines) {
    const char *cursor = text;
    int line_number = 0;
    if (!cursor || max_chars < 1 || max_lines < 1) return;
    while (*cursor && line_number < max_lines) {
        char line[160];
        size_t length = strlen(cursor);
        size_t take = length < (size_t)max_chars ? length : (size_t)max_chars;
        if (length > take) {
            size_t split = take;
            while (split > 0 && cursor[split] != ' ') split--;
            if (split > 0) take = split;
        }
        if (take >= sizeof(line)) take = sizeof(line) - 1;
        memcpy(line, cursor, take);
        line[take] = 0;
        draw_text(x, y + line_number * ((int)size + 5), size, color, line);
        cursor += take;
        while (*cursor == ' ') cursor++;
        line_number++;
    }
}

static void draw_round_rect(int x, int y, int w, int h, int radius, u32 color) {
    if (radius < 1) {
        GRRLIB_Rectangle(x, y, w, h, color, 1);
        return;
    }
    GRRLIB_Rectangle(x + radius, y, w - radius * 2, h, color, 1);
    GRRLIB_Rectangle(x, y + radius, w, h - radius * 2, color, 1);
    GRRLIB_Circle(x + radius, y + radius, radius, color, 1);
    GRRLIB_Circle(x + w - radius, y + radius, radius, color, 1);
    GRRLIB_Circle(x + radius, y + h - radius, radius, color, 1);
    GRRLIB_Circle(x + w - radius, y + h - radius, radius, color, 1);
}

static void draw_gradient_header(void) {
    int y;
    for (y = 0; y < 70; y++) {
        int g = 151 - (y * 49 / 70);
        int b = 211 - (y * 48 / 70);
        GRRLIB_Rectangle(0, y, 640, 1, RGBA(0, g, b, 255), 1);
    }
    GRRLIB_Rectangle(0, 68, 640, 2, RGBA(255, 255, 255, 130), 1);
}

static void draw_panel(int x, int y, int w, int h) {
    draw_round_rect(x, y, w, h, 12, C_BORDER);
    draw_round_rect(x + 2, y + 2, w - 4, h - 4, 10, C_WHITE);
}

static void draw_button(int x, int y, int w, const char *label, bool active) {
    u32 fill = active ? RGBA(0, 119, 184, 255) : RGBA(247, 253, 255, 255);
    u32 ink = active ? C_WHITE : C_NAVY;
    draw_round_rect(x, y + 1, w, 30, 9, C_BORDER);
    draw_round_rect(x + 1, y, w - 2, 27, 8, fill);
    if (!active) GRRLIB_Rectangle(x + 10, y + 3, w - 20, 1, RGBA(255, 255, 255, 220), 1);
    draw_text(x + 12, y + 7, 14, ink, label);
}

static void draw_home_menu_overlay(void) {
    int i;
    const u32 white = RGBA(255,255,255,255);
    const u32 black = RGBA(0,0,0,255);
    const bool close_hover = false;

    /* Original WiiXplorer artwork, native-size and bottom/top aligned. */
    WPADData *pointer = WPAD_Data(0);
    bool top_hover = pointer && pointer->ir.valid && pointer->ir.y < (hm_top ? hm_top->h : 90);
    bool bottom_hover = pointer && pointer->ir.valid && pointer->ir.y >= (480 - (hm_bottom ? hm_bottom->h : 90));
    if (top_hover && hm_top_over) GRRLIB_DrawImg(0, 0, hm_top_over, 0, 1, 1, white);
    else if (hm_top) GRRLIB_DrawImg(0, 0, hm_top, 0, 1, 1, white);
    if (bottom_hover && hm_bottom_over) GRRLIB_DrawImg(0, 480 - hm_bottom_over->h, hm_bottom_over, 0, 1, 1, white);
    else if (hm_bottom) GRRLIB_DrawImg(0, 480 - hm_bottom->h, hm_bottom, 0, 1, 1, white);

    /* Header title and close control use WiiXplorer's original placement. */
    draw_text(30, 40, 40, white, "Home Menu");
    if (hm_close) GRRLIB_DrawImg(640 - hm_close->w - 20, 30, hm_close, 0, 1, 1, white);
    (void)close_hover;

    if (home_menu_page == 0) {
        int left_x = 320 - 140 - (hm_button ? hm_button->w / 2 : 90);
        int right_x = 320 + 140 - (hm_button ? hm_button->w / 2 : 90);
        int y = 240 - (hm_button ? hm_button->h / 2 : 22);
        if (hm_button) {
            GRRLIB_DrawImg(left_x, y, hm_button, 0, 1, 1, white);
            GRRLIB_DrawImg(right_x, y, hm_button, 0, 1, 1, white);
        }
        draw_text(left_x + 18, y + 8, 28, black, "Menu");
        draw_text(right_x + 18, y + 8, 28, black, "Shutdown");
    } else if (home_menu_page == 1) {
        draw_text(110, 190, 22, black, "Return to WiiXplorer's exit menu?");
        draw_text(110, 230, 16, black, "Choose Homebrew Channel, Wii Menu, or Cancel.");
        draw_text(110, 285, 20, black, home_menu_selection == 0 ? "> Homebrew Channel" : "  Homebrew Channel");
        draw_text(110, 315, 20, black, home_menu_selection == 1 ? "> Wii Menu" : "  Wii Menu");
        draw_text(110, 345, 20, black, home_menu_selection == 2 ? "> Cancel" : "  Cancel");
    } else {
        draw_text(110, 190, 22, black, "Shutdown the Wii?");
        draw_text(110, 230, 16, black, "Choose a power state.");
        draw_text(110, 285, 20, black, home_menu_selection == 0 ? "> To Standby" : "  To Standby");
        draw_text(110, 315, 20, black, home_menu_selection == 1 ? "> To Idle" : "  To Idle");
        draw_text(110, 345, 20, black, home_menu_selection == 2 ? "> Cancel" : "  Cancel");
    }

    if (hm_wiimote) GRRLIB_DrawImg(45, 480 - hm_wiimote->h - 232, hm_wiimote, 0, 1, 1, white);

    /* WiiXplorer's player/battery row: 108 px spacing, bottom anchored. */
    for (i = 0; i < 4; ++i) {
        int x = 178 + i * 108;
        int connected = WPAD_Probe(i, NULL) == WPAD_ERR_NONE;
        int level = connected ? (WPAD_BatteryLevel(i) * 4) / 100 : 0;
        char player[3] = {'P', (char)('1' + i), 0};
        draw_text(x, 480 - 76 - 28, 28, white, player);
        if (hm_battery_bar)
            GRRLIB_DrawImg(214 + i * 108, 480 - 80 - hm_battery_bar->h,
                           hm_battery_bar, 0, 1, 1,
                           connected ? white : RGBA(255,255,255,130));
        if (hm_battery) {
            /* Battery PNG is a horizontal 5-frame strip, matching WiiXplorer's tiling. */
            int frame = connected ? (level > 4 ? 4 : level) : 0;
            int frame_w = hm_battery->w / 5;
            GRRLIB_DrawPart(216 + i * 108, 480 - 84 - hm_battery->h,
                            frame * frame_w, 0, frame_w, hm_battery->h,
                            hm_battery, 0, 1, 1, white);
        }
    }
}

static void draw_ui(void) {
    int i, end;
    GRRLIB_FillScreen(C_BG);

    /* Glossy blue header, rounded navigation buttons and Wii Menu palette. */
    draw_gradient_header();
    draw_text(24, 14, 23, C_WHITE, "Wii Channel Creator");
    draw_text(25, 43, 11, RGBA(224, 246, 255, 255), "FORWARDER TARGET SELECT");
    draw_button(430, 18, 82, "BROWSE", active_tab == 0);
    draw_button(520, 18, 96, "ABOUT", active_tab == 1);

    if (detail_mode != 0) {
        draw_panel(22, 91, 596, 324);
        draw_text(42, 111, 20, C_NAVY, detail_mode == 1 ? "Homebrew application" : "Prepared media project");
        draw_text(42, 144, 17, C_TEXT, detail_title);
        if (detail_mode == 1) {
            draw_text(42, 187, 12, C_MUTED, "Coder");
            draw_text(170, 187, 13, C_TEXT, detail_line1);
            draw_text(42, 215, 12, C_MUTED, "Version");
            draw_text(170, 215, 13, C_TEXT, detail_line2);
            draw_text(42, 250, 12, C_MUTED, "Short description");
            draw_wrapped_text(42, 272, 13, C_TEXT, detail_line3, 76, 2);
            draw_text(42, 310, 12, C_MUTED, "Description");
            draw_wrapped_text(42, 332, 11, C_TEXT, detail_line4, 82, 2);
            draw_text(42, 375, 11, C_GREEN, has_file(detail_path, "boot.dol") ? "boot.dol detected" : "boot.elf detected");
            draw_text(42, 393, 11, C_BLUE, "A  Use as forwarder target");
        } else {
            draw_text(42, 187, 12, C_MUTED, "Project name");
            draw_text(170, 187, 13, C_TEXT, detail_line1);
            draw_text(42, 215, 12, C_MUTED, "Created");
            draw_text(170, 215, 11, C_TEXT, detail_line2);
            draw_text(42, 250, 12, C_MUTED, "Preparation status");
            draw_wrapped_text(42, 274, 12, C_TEXT, detail_line3, 78, 2);
            draw_text(42, 332, 12, C_GREEN, "project.json detected");
        }
    } else if (creation_mode) {
        draw_panel(22, 91, 596, 324);
        draw_text(42, 111, 20, C_NAVY, "Create forwarder channel");
        draw_text(42, 151, 12, C_MUTED, "Selected Homebrew application");
        draw_wrapped_text(42, 174, 13, C_TEXT, selected_target, 72, 2);
        draw_text(42, 226, 12, C_MUTED, "Channel target");
        draw_text(190, 226, 14, C_TEXT, console_target < 0 ? "Not detected — press 1 to choose" :
                  (console_target ? "Wii U (vWii)" : "Nintendo Wii"));
        draw_text(42, 260, 12, C_MUTED, "Generated title ID");
        draw_text(190, 260, 15, C_BLUE, generated_title_id[0] ? generated_title_id : "----");
        draw_text(42, 305, 12, C_TEXT, "The WAD will be saved to sd:/wad (or usb:/wad).");
        draw_wrapped_text(42, 345, 11, C_MUTED, wad_status, 82, 2);
        draw_button(42, 382, 180, "CREATE WAD  (A)", true);
        draw_button(238, 382, 160, "SWITCH CONSOLE (1)", false);
    } else if (preview_active && preview_texture) {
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
        draw_panel(22, 94, 596, 300);
        draw_text(45, 119, 19, C_NAVY, "About this application");
        draw_text(45, 158, 13, C_TEXT, "Choose a Homebrew application from sd:/apps/.");
        draw_text(45, 184, 13, C_TEXT, "Press 1 to switch to usb1:/apps/.");
        draw_text(45, 210, 13, C_TEXT, "Folders with boot.dol or boot.elf are selectable.");
        draw_text(45, 252, 13, C_TEXT, "Open an app folder, then press A to select it.");
        draw_text(45, 278, 13, C_TEXT, "The executable becomes the forwarder target.");
        draw_text(45, 336, 12, C_MUTED, target_selected ? selected_target : "No forwarder target selected.");
    } else {
        GRRLIB_Rectangle(22, 91, 596, 48, C_WHITE, 1);
        GRRLIB_Rectangle(22, 91, 596, 48, C_BORDER, 0);
        draw_text(36, 101, 13, C_NAVY, device_name);
        draw_text(36, 119, 11, C_MUTED, current_path);
        draw_text(470, 106, 12, C_BLUE, "A  OPEN");
        draw_text(548, 106, 12, C_BLUE, "B  BACK");

        draw_panel(22, 149, 596, 266);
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
    draw_text(24, 444, 12, C_MUTED, creation_mode ? wad_status : target_selected ? selected_target_name : status_text);
    draw_text(24, 463, 10, C_MUTED, creation_mode ? "A Create WAD   1 Switch Wii/vWii   B Back   HOME Exit" : detail_mode ? "A Select target   B Back   HOME Exit" : preview_active ? "B Close preview   HOME Exit" : "D-PAD Navigate   A Open/select   B Back   1 Switch SD/USB   HOME Exit");

    /* Native IR pointer marker. The supplied ANI cursor is desktop-only. */
    WPADData *wd = WPAD_Data(0);
    if (wd && wd->ir.valid) {
        GRRLIB_Circle(wd->ir.x, wd->ir.y, 8, RGBA(255,255,255,230), 1);
        GRRLIB_Circle(wd->ir.x, wd->ir.y, 5, C_BLUE, 1);
    }
    if (home_menu_open) draw_home_menu_overlay();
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

    hm_top = GRRLIB_LoadTexture(homemenu_top_png);
    hm_top_over = GRRLIB_LoadTexture(homemenu_top_over_png);
    hm_bottom = GRRLIB_LoadTexture(homemenu_bottom_png);
    hm_bottom_over = GRRLIB_LoadTexture(homemenu_bottom_over_png);
    hm_button = GRRLIB_LoadTexture(homemenu_button_png);
    hm_close = GRRLIB_LoadTexture(homemenu_close_png);
    hm_wiimote = GRRLIB_LoadTexture(wiimote_png);
    hm_battery = GRRLIB_LoadTexture(battery_png);
    hm_battery_bar = GRRLIB_LoadTexture(battery_bar_png);

    console_target = detect_console_target();
    if (!fatInitDefault()) {
        snprintf(status_text, sizeof(status_text), "Storage init failed. Check FAT32 SD/USB.");
    } else {
        snprintf(current_path, sizeof(current_path), "sd:/apps/");
        snprintf(device_name, sizeof(device_name), "SD APPS");
        scan_directory();
        if (entry_count == 0) {
            snprintf(current_path, sizeof(current_path), "usb1:/apps/");
            snprintf(device_name, sizeof(device_name), "USB APPS");
            scan_directory();
            if (entry_count == 0) {
                snprintf(current_path, sizeof(current_path), "usb:/apps/");
                scan_directory();
            }
        }
    }

    while (SYS_MainLoop()) {
        WPAD_ScanPads();
        u32 down = WPAD_ButtonsDown(0);
        WPADData *wd = WPAD_Data(0);

        if (home_menu_open) {
            if ((down & (WPAD_BUTTON_HOME | WPAD_BUTTON_B)) != 0) {
                if (home_menu_page == 0) home_menu_open = false;
                else { home_menu_page = 0; home_menu_selection = 0; }
            } else {
                if (wd && wd->ir.valid && (down & WPAD_BUTTON_A)) {
                    float px = wd->ir.x, py = wd->ir.y;
                    if ((hm_top && py < hm_top->h) ||
                        (hm_bottom && py >= 480 - hm_bottom->h)) {
                        home_menu_open = false;
                        draw_ui();
                        continue;
                    } else if (home_menu_page == 0 && hm_button &&
                               py >= 240 - hm_button->h/2 && py <= 240 + hm_button->h/2) {
                        int left = 320 - 140 - hm_button->w/2;
                        int right = 320 + 140 - hm_button->w/2;
                        if (px >= left && px <= left + hm_button->w) home_menu_selection = 0;
                        else if (px >= right && px <= right + hm_button->w) home_menu_selection = 1;
                    } else if (home_menu_page != 0 && py >= 274 && py <= 304) {
                        if (px >= 92 && px <= 224) home_menu_selection = 0;
                        else if (px >= 254 && px <= 386) home_menu_selection = 1;
                        else if (px >= 416 && px <= 548) home_menu_selection = 2;
                    }
                } else if (down & (WPAD_BUTTON_LEFT | WPAD_BUTTON_RIGHT)) {
                    int choices = home_menu_page == 0 ? 2 : 3;
                    home_menu_selection = (home_menu_selection + 1) % choices;
                }

                if (down & WPAD_BUTTON_A) {
                    if (home_menu_page == 0) {
                        home_menu_page = home_menu_selection == 0 ? 1 : 2;
                        home_menu_selection = 0;
                    } else if (home_menu_page == 1) {
                        if (home_menu_selection == 0) exit(0); /* Return to the Homebrew Channel loader. */
                        if (home_menu_selection == 1) SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0);
                        home_menu_page = 0;
                        home_menu_selection = 0;
                    } else {
                        if (home_menu_selection == 0) SYS_ResetSystem(SYS_POWEROFF_STANDBY, 0, 0);
                        if (home_menu_selection == 1) SYS_ResetSystem(SYS_POWEROFF_IDLE, 0, 0);
                        home_menu_page = 0;
                        home_menu_selection = 0;
                    }
                }
            }
            draw_ui();
            continue;
        }

        if (down & WPAD_BUTTON_HOME) {
            home_menu_open = true;
            home_menu_page = 0;
            home_menu_selection = 0;
            draw_ui();
            continue;
        }

        if (down & WPAD_BUTTON_1) {
            if (creation_mode) {
                console_target = console_target == 0 ? 1 : 0;
                make_title_id(selected_target, console_target, generated_title_id);
                snprintf(wad_status, sizeof(wad_status), "Ready to create a %s forwarder WAD.",
                         console_target ? "vWii" : "Wii");
            } else if (!detail_mode && !preview_active) {
                switch_device();
            }
        }

        if (down & WPAD_BUTTON_B) {
            if (creation_mode) {
                creation_mode = false;
                target_selected = false;
                snprintf(status_text, sizeof(status_text), "Choose a Homebrew application.");
            } else if (detail_mode) {
                detail_mode = 0;
            } else if (preview_active) {
                preview_active = false;
                if (preview_texture) {
                    GRRLIB_FreeTexture(preview_texture);
                    preview_texture = NULL;
                }
            } else if (active_tab == 1) {
                active_tab = 0;
            } else if (!strcmp(current_path, "sd:/") ||
                       !strcmp(current_path, "usb:/") ||
                       !strcmp(current_path, "sd:/apps/") ||
                       !strcmp(current_path, "usb1:/apps/") ||
                       !strcmp(current_path, "usb:/apps/")) {
                switch_device();
            } else {
                go_up();
            }
        }

        if (creation_mode) {
            if (down & WPAD_BUTTON_A) {
                const char *error = create_forwarder_wad();
                if (error)
                    snprintf(wad_status, sizeof(wad_status), "WAD creation failed: %.150s", error);
            }
        } else if (detail_mode) {
            if (down & WPAD_BUTTON_A) {
                char executable[PATH_SIZE];
                if (has_file(detail_path, "boot.dol"))
                    snprintf(executable, sizeof(executable), "%s/boot.dol", detail_path);
                else
                    snprintf(executable, sizeof(executable), "%s/boot.elf", detail_path);

                snprintf(selected_target, sizeof(selected_target), "%s",
                         forwarder_relative_path(executable));
                snprintf(selected_target_name, sizeof(selected_target_name),
                         "Target: %.110s", detail_title);
                target_selected = true;
                detail_mode = 0;
                creation_mode = true;
                make_title_id(selected_target, console_target < 0 ? 0 : console_target,
                              generated_title_id);
                if (console_target < 0) {
                    snprintf(wad_status, sizeof(wad_status),
                             "Console not detected. Press 1 to choose Wii or vWii.");
                } else {
                    snprintf(wad_status, sizeof(wad_status),
                             "Ready to create a %s forwarder WAD.",
                             console_target ? "vWii" : "Wii");
                }
            }
        } else if (!preview_active && active_tab == 0) {
            if ((down & WPAD_BUTTON_UP) && selected > 0) selected--;
            if ((down & WPAD_BUTTON_DOWN) && selected + 1 < entry_count) selected++;
            if (selected < scroll_offset) scroll_offset = selected;
            if (selected >= scroll_offset + VISIBLE_ROWS)
                scroll_offset = selected - VISIBLE_ROWS + 1;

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
                if (!strncmp(current_path, "sd:/", 4))
                    snprintf(current_path, sizeof(current_path), "sd:/apps/");
                else
                    snprintf(current_path, sizeof(current_path), "usb1:/apps/");
                scan_directory();
            }
        } else if (!preview_active && active_tab == 1 && (down & WPAD_BUTTON_A)) {
            active_tab = 0;
        }

        draw_ui();
    }

    if (preview_texture) GRRLIB_FreeTexture(preview_texture);
    if (hm_top) GRRLIB_FreeTexture(hm_top);
    if (hm_top_over) GRRLIB_FreeTexture(hm_top_over);
    if (hm_bottom) GRRLIB_FreeTexture(hm_bottom);
    if (hm_bottom_over) GRRLIB_FreeTexture(hm_bottom_over);
    if (hm_button) GRRLIB_FreeTexture(hm_button);
    if (hm_close) GRRLIB_FreeTexture(hm_close);
    if (hm_wiimote) GRRLIB_FreeTexture(hm_wiimote);
    if (hm_battery) GRRLIB_FreeTexture(hm_battery);
    if (hm_battery_bar) GRRLIB_FreeTexture(hm_battery_bar);
    GRRLIB_Exit();
    return 0;
}
