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
#include "wii_pointer_png.h"
#include <wiiuse/wpad.h>
#include <ogc/system.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

/* WiiXplorer GUI framework lifecycle, hosted by WCC. */
#ifdef __cplusplus
extern "C" {
#endif
void wcc_gui_init(void);
void wcc_gui_update(void);
void wcc_gui_draw(void);
void wcc_gui_shutdown(void);
void wcc_draw_screen_content(void);
#ifdef __cplusplus
}
#endif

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
static GRRLIB_texImg *wii_cursor = NULL;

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

static int home_menu_anim = 0;       /* 0..50, matching WiiXplorer's effect duration */
static bool home_menu_closing = false;

#define HOME_ANIM_FRAMES 50
#define HOME_TOP_H 112
#define HOME_BUTTON_W 248
#define HOME_BUTTON_H 112

static void draw_home_texture_alpha(GRRLIB_texImg *texture, f32 x, f32 y,
                                    f32 scale, u8 alpha) {
    if (texture)
        GRRLIB_DrawImg(x, y, texture, 0, scale, scale,
                       RGBA(255, 255, 255, alpha));
}

static void draw_home_menu_overlay(void) {
    const f32 t = (f32)home_menu_anim / (f32)HOME_ANIM_FRAMES;
    const f32 top_y = -HOME_TOP_H + HOME_TOP_H * t;
    const f32 bottom_y = 480.0f - HOME_TOP_H * t;
    const int left_x = 56;       /* Original center alignment, then -140px */
    const int right_x = 336;     /* Original center alignment, then +140px */
    const int button_y = 184;    /* Vertically centered, native 248x112 size */
    const int close_x = 436;     /* Right aligned, 20px inset */
    const int close_y = 30;
    const int alpha = (int)(255.0f * t);
    const char *left_label = "Menu";
    const char *right_label = "Shutdown";
    const char *heading = "Home Menu";
    WPADData *pointer = WPAD_Data(0);
    bool pointer_valid = pointer && pointer->ir.valid;
    bool top_hover = pointer_valid && pointer->ir.x >= 0 &&
                     pointer->ir.x < 640 && pointer->ir.y >= 0 &&
                     pointer->ir.y < 112;
    bool bottom_hover = pointer_valid && pointer->ir.x >= 0 &&
                        pointer->ir.x < 640 && pointer->ir.y >= 368 &&
                        pointer->ir.y < 480;
    bool left_hover = pointer_valid && pointer->ir.x >= left_x &&
                      pointer->ir.x < left_x + HOME_BUTTON_W &&
                      pointer->ir.y >= button_y &&
                      pointer->ir.y < button_y + HOME_BUTTON_H;
    bool right_hover = pointer_valid && pointer->ir.x >= right_x &&
                       pointer->ir.x < right_x + HOME_BUTTON_W &&
                       pointer->ir.y >= button_y &&
                       pointer->ir.y < button_y + HOME_BUTTON_H;
    f32 left_scale = (home_menu_selection == 0 || left_hover) ? 1.04f : 1.0f;
    f32 right_scale = (home_menu_selection == 1 || right_hover) ? 1.04f : 1.0f;
    int i;

    /* WiiXplorer's panel textures are 768x112. Its original left alignment
       places them at x=0 in the 640px Wii viewport, clipping 64px at right. */
    GRRLIB_Rectangle(0, 0, 640, 480,
                     RGBA(0, 0, 0, (u8)(105.0f * t)), 1);
    draw_home_texture_alpha(top_hover && hm_top_over ? hm_top_over : hm_top,
                            0.0f, top_y, 1.0f, (u8)alpha);
    draw_home_texture_alpha(bottom_hover && hm_bottom_over ? hm_bottom_over : hm_bottom,
                            0.0f, bottom_y, 1.0f, (u8)alpha);

    if (home_menu_page == 1) {
        heading = "Return to";
        left_label = "Homebrew";
        right_label = "Wii Menu";
    } else if (home_menu_page == 2) {
        heading = "Power";
        left_label = "Standby";
        right_label = "Idle";
    }

    draw_text(30, (int)(40 - 24 * (1.0f - t)), 40, 
              RGBA(255, 255, 255, alpha), heading);

    /* Original close image is 184x56, right-aligned with a 20px inset. */
    draw_home_texture_alpha(hm_close, (f32)close_x, top_y + close_y,
                            1.0f, (u8)alpha);
    draw_text(close_x + 55, (int)(top_y + close_y + 17), 28,
              RGBA(35, 35, 35, alpha), "Close");

    /* Original buttons are 248x112 and sit at x=56/336, y=184. */
    draw_home_texture_alpha(hm_button,
        left_x + HOME_BUTTON_W * (1.0f - left_scale) * 0.5f,
        button_y + HOME_BUTTON_H * (1.0f - left_scale) * 0.5f,
        left_scale, (u8)alpha);
    draw_home_texture_alpha(hm_button,
        right_x + HOME_BUTTON_W * (1.0f - right_scale) * 0.5f,
        button_y + HOME_BUTTON_H * (1.0f - right_scale) * 0.5f,
        right_scale, (u8)alpha);

    /* WiiXplorer's button labels are 28px and centered in each button. */
    draw_text(left_x + (home_menu_page == 0 ? 83 : 45),
              button_y + 42, 28, RGBA(35, 35, 35, alpha), left_label);
    draw_text(right_x + (home_menu_page == 0 ? 63 : 42),
              button_y + 42, 28, RGBA(35, 35, 35, alpha), right_label);

    /* WiiXplorer places the remote graphic at (45,232), at native size. */
    draw_home_texture_alpha(hm_wiimote, 45.0f,
                            232.0f + 112.0f * (1.0f - t),
                            1.0f, (u8)alpha);

    /* Four controller slots, matching WiiXplorer's 108px spacing. */
    for (i = 0; i < 4; ++i) {
        int x = 178 + i * 108;
        int battery_x = 214 + i * 108;
        int level = 0;
        bool connected = WPAD_Probe(i, NULL) == WPAD_ERR_NONE;

        if (connected) {
            level = WPAD_BatteryLevel(i) * 4 / 100;
            if (level > 4) level = 4;
        }

        draw_text(x, (int)(404 + 112.0f * (1.0f - t)), 28,
                  RGBA(255, 255, 255, connected ? alpha : alpha / 2),
                  i == 0 ? "P1" : i == 1 ? "P2" : i == 2 ? "P3" : "P4");

        draw_home_texture_alpha(hm_battery_bar, (f32)battery_x,
                                400.0f + 112.0f * (1.0f - t),
                                1.0f, (u8)(connected ? alpha : alpha / 2));
        draw_home_texture_alpha(hm_battery, (f32)(battery_x + 2),
                                396.0f + 112.0f * (1.0f - t),
                                1.0f, (u8)(connected ? alpha : alpha / 2));

        if (connected && level > 0) {
            GRRLIB_Rectangle(battery_x + 12, (int)(406 + 112.0f * (1.0f - t)),
                             level * 5, 5, RGBA(75, 210, 110, alpha), 1);
        }
    }

}

static void close_home_menu(void) {
    if (!home_menu_open || home_menu_closing) return;
    home_menu_closing = true;
}

static void update_home_menu_animation(void) {
    if (!home_menu_open) return;

    if (home_menu_closing) {
        if (home_menu_anim > 0) {
            --home_menu_anim;
        } else {
            home_menu_open = false;
            home_menu_closing = false;
            home_menu_page = 0;
            home_menu_selection = 0;
        }
    } else if (home_menu_anim < HOME_ANIM_FRAMES) {
        ++home_menu_anim;
    }
}

static void activate_home_menu_selection(void) {
    if (home_menu_closing || home_menu_anim < HOME_ANIM_FRAMES) return;

    if (home_menu_page == 0) {
        home_menu_page = home_menu_selection == 0 ? 1 : 2;
        home_menu_selection = 0;
        return;
    }

    if (home_menu_page == 1) {
        if (home_menu_selection == 0) {
            close_home_menu();
            exit(0);
        } else if (home_menu_selection == 1) {
            close_home_menu();
            SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0);
        } else {
            home_menu_page = 0;
            home_menu_selection = 0;
        }
        return;
    }

    if (home_menu_selection == 0) {
        close_home_menu();
        SYS_ResetSystem(SYS_POWEROFF_STANDBY, 0, 0);
    } else if (home_menu_selection == 1) {
        close_home_menu();
        SYS_ResetSystem(SYS_POWEROFF_IDLE, 0, 0);
    } else {
        home_menu_page = 0;
        home_menu_selection = 0;
    }
}

static void handle_home_menu_input(u32 down, WPADData *wd) {
    const int left_x = 56;
    const int right_x = 336;
    const int button_y = 184;

    if (home_menu_closing || home_menu_anim < HOME_ANIM_FRAMES) return;

    if (down & (WPAD_BUTTON_HOME | WPAD_BUTTON_B)) {
        if (home_menu_page != 0 && (down & WPAD_BUTTON_B)) {
            home_menu_page = 0;
            home_menu_selection = 0;
        } else {
            close_home_menu();
        }
        return;
    }

    if (down & WPAD_BUTTON_LEFT) home_menu_selection = 0;
    if (down & WPAD_BUTTON_RIGHT) home_menu_selection = 1;

    if (wd && wd->ir.valid && (down & WPAD_BUTTON_A)) {
        float x = wd->ir.x;
        float y = wd->ir.y;

        if (x >= 436 && x <= 620 && y >= 30 && y <= 86) {
            close_home_menu();
            return;
        }
        if ((y >= 0 && y < HOME_TOP_H) || (y >= 368 && y < 480)) {
            close_home_menu();
            return;
        }
        if (y >= button_y && y < button_y + HOME_BUTTON_H) {
            if (x >= left_x && x < left_x + HOME_BUTTON_W)
                home_menu_selection = 0;
            else if (x >= right_x && x < right_x + HOME_BUTTON_W)
                home_menu_selection = 1;
            else
                return;
            activate_home_menu_selection();
        }
        return;
    }

    if (down & WPAD_BUTTON_A)
        activate_home_menu_selection();
}

void wcc_draw_screen_content(void) {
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

    if (home_menu_open) draw_home_menu_overlay();

}

/* Kept outside the GUI tree so the pointer is always the topmost layer. */
static void draw_wii_pointer_overlay(void) {
    WPADData *wd = WPAD_Data(0);
    if (wii_cursor && wd && wd->ir.valid) {
        GRRLIB_DrawImg(wd->ir.x - 12.0f, wd->ir.y - 10.0f,
                       wii_cursor, 0, 0.5f, 0.5f, C_WHITE);
    }
}

static void draw_ui(void) {
    wcc_gui_update();
    wcc_gui_draw();
    draw_wii_pointer_overlay();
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
    wcc_gui_init();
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
    wii_cursor = GRRLIB_LoadTexture(wii_pointer_png);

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
            handle_home_menu_input(down, wd);
            update_home_menu_animation();
            draw_ui();
            continue;
        }

        if (down & WPAD_BUTTON_HOME) {
            home_menu_open = true;
            home_menu_closing = false;
            home_menu_anim = 0;
            home_menu_page = 0;
            home_menu_selection = 0;
            /* Let the normal frame renderer draw the overlay exactly once. */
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

    wcc_gui_shutdown();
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
    if (wii_cursor) GRRLIB_FreeTexture(wii_cursor);
    GRRLIB_Exit();
    return 0;
}
