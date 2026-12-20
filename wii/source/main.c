/*
 * Wii Channel Creator - graphical channel project exporter.
 * Browses sd:/apps/ and usb1:/apps/ for boot.dol / boot.elf targets.
 */
#include <grrlib.h>
#include <fat.h>
#include <malloc.h>
#include "version.h"
#include <wiiupdate.h>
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
#include <errno.h>
#include <limits.h>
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
void wcc_gui_keyboard_open(const char *initial);
int wcc_gui_keyboard_active(void);
int wcc_gui_keyboard_poll(char *out, unsigned size);
void wcc_draw_panel(int x, int y, int width, int height);
void wcc_draw_header_background(void);
void wcc_draw_screen_content(void);
void wcc_draw_home_menu_overlay(void);
void wcc_draw_home_menu_button(int index);
void wcc_draw_home_menu_foreground(void);
void wcc_gui_draw_text(int x, int y, unsigned size, u32 color, const char *text);
void wcc_gui_draw_rect(float x, float y, float width, float height, u32 rgba, int filled);
void wcc_gui_draw_circle(float x, float y, float radius, u32 rgba);
void wcc_gui_draw_texture(GRRLIB_texImg *texture, f32 x, f32 y, f32 scaleX, f32 scaleY, u8 alpha);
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
static bool scan_truncated = false;
static int selected = 0;
static int scroll_offset = 0;
static char current_path[PATH_SIZE] = "sd:/";
static char device_name[16] = "SD CARD";
static char status_text[128] = "Ready";
static int active_tab = 0;
static bool storage_ready = false;
static bool show_hidden = false;
static bool preview_active = false;
static GRRLIB_texImg *preview_texture = NULL;
static char selected_target[PATH_SIZE] = "";
static char selected_target_device[8] = "sd:/";
static char selected_target_name[128] = "";
static bool target_selected = false;
static bool creation_mode = false;
/* 0 = choose Homebrew target, 1 = choose the .app banner template. */
static bool app_picker_mode = false;
static char selected_app_file[PATH_SIZE] = "";
static char selected_app_title[128] = "";
static char output_app_path[PATH_SIZE] = "";
static int console_target = -1; /* -1 unknown, 0 Wii, 1 vWii */

static char export_status[192] = "Choose a console target, then export the banner project.";
static char preview_path[PATH_SIZE] = "";
static int detail_mode = 0; /* 1 = Homebrew app, 2 = prepared project */
static char detail_path[PATH_SIZE] = "";
static char detail_title[128] = "";
static char detail_line1[192] = "";
static char detail_line2[192] = "";
static char detail_line3[192] = "";
static char detail_line4[192] = "";

/* GitHub release updater state. The installed version is persisted beside boot.dol. */
static char installed_version[32] = WCC_DEFAULT_VERSION;
static int updater_started = 0;
static int update_modal_open = 0;
static wiiupdate_popup update_popup;


/* WiiXplorer-style HOME overlay, ported to this GRRLIB application. */
static bool home_menu_open = false;
static int home_menu_page = 0; /* 0 = main, 1 = Wii Menu confirmation, 2 = shutdown confirmation */
static int home_menu_selection = 0;

static GRRLIB_texImg *hm_top = NULL, *hm_top_over = NULL;
static GRRLIB_texImg *hm_bottom = NULL, *hm_bottom_over = NULL;
static GRRLIB_texImg *hm_button = NULL, *hm_close = NULL, *hm_wiimote = NULL;
static GRRLIB_texImg *hm_battery = NULL, *hm_battery_bar = NULL;
static GRRLIB_texImg *wii_cursor = NULL;

static const u32 C_NAVY     = RGBA(0, 75, 125, 255);
static const u32 C_BLUE     = RGBA(0, 139, 205, 255);
static const u32 C_WHITE    = RGBA(255, 255, 255, 255);
static const u32 C_TEXT     = RGBA(34, 67, 88, 255);
static const u32 C_MUTED    = RGBA(91, 123, 142, 255);
static const u32 C_BORDER   = RGBA(160, 207, 231, 255);
static const u32 C_GREEN    = RGBA(43, 139, 102, 255);

static int detect_console_target(void) {
    if (*(vu32 *)0xCD800064 != 0xFFFFFFFF) return -1;
    return ((*(vu32 *)0xCD8005A0 >> 16) == 0xCAFE) ? 1 : 0;
}

static bool copy_stream_exact(FILE *source, FILE *destination, unsigned long expected_size) {
    u8 buffer[8192];
    unsigned long copied = 0;
    while (copied < expected_size) {
        unsigned long remaining = expected_size - copied;
        size_t request = remaining < sizeof(buffer) ? (size_t)remaining : sizeof(buffer);
        size_t count = fread(buffer, 1, request, source);
        if (count == 0 || fwrite(buffer, 1, count, destination) != count)
            return false;
        copied += (unsigned long)count;
    }
    if (ferror(source) || ferror(destination) || fgetc(source) != EOF || ferror(source))
        return false;
    return fflush(destination) == 0;
}


static bool normalize_boot_path(const char *argument, char *out, size_t out_size) {
    const char *relative;
    size_t length;
    if (!argument || !out || out_size == 0)
        return false;

    if (!strncmp(argument, "usb:/", 5)) {
        if (snprintf(out, out_size, "usb1:/%s", argument + 5) >= (int)out_size)
            return false;
    } else if (!strncmp(argument, "sd:/", 4) ||
               !strncmp(argument, "usb1:/", 6)) {
        if (snprintf(out, out_size, "%s", argument) >= (int)out_size)
            return false;
    } else {
        out[0] = 0;
        return false;
    }

    length = strlen(out);
    {
        const char *last_slash = strrchr(out, '/');
        const char *device_root = out + (out[0] == 's' ? 3 : 5);
        if (length < 12 || !last_slash || last_slash <= device_root ||
            strcasecmp(last_slash + 1, "boot.dol") != 0) {
            out[0] = 0;
            return false;
        }
    }
    relative = out + (out[0] == 's' ? 4 : 6);
    while (*relative) {
        const char *component = relative;
        size_t component_length;
        while (*relative && *relative != '/') {
            unsigned char ch = (unsigned char)*relative;
            if (ch < 0x20 || ch == 0x7f || ch == '\\' || ch == ':') {
                out[0] = 0;
                return false;
            }
            ++relative;
        }
        component_length = (size_t)(relative - component);
        if (component_length == 0 ||
            (component_length == 1 && component[0] == '.') ||
            (component_length == 2 && component[0] == '.' && component[1] == '.')) {
            out[0] = 0;
            return false;
        }
        if (*relative == '/') {
            ++relative;
            if (!*relative || *relative == '/') {
                out[0] = 0;
                return false;
            }
        }
    }
    return true;
}

static void load_installed_version(const char *argv0) {
    char version_path[PATH_SIZE];
    char *slash;
    FILE *file;
    char candidate[sizeof(installed_version)];
    size_t n;

    if (!argv0 || !argv0[0])
        return;

    snprintf(version_path, sizeof(version_path), "%s", argv0);
    slash = strrchr(version_path, '/');
    if (!slash)
        return;
    slash[1] = 0;
    if (strlen(version_path) + sizeof("version.txt") >= sizeof(version_path))
        return;
    strcat(version_path, "version.txt");

    file = fopen(version_path, "r");
    if (file) {
        if (fgets(candidate, sizeof(candidate), file)) {
            candidate[sizeof(candidate) - 1] = 0;
            n = strlen(candidate);
            while (n && (candidate[n - 1] == '\n' ||
                         candidate[n - 1] == '\r' ||
                         candidate[n - 1] == ' ' ||
                         candidate[n - 1] == '\t'))
                candidate[--n] = 0;
            if (n > 0) {
                bool valid = false;
                for (size_t i = 0; i < n; ++i) {
                    if (isdigit((unsigned char)candidate[i]) ||
                        candidate[i] == '.') {
                        valid = true;
                    } else {
                        valid = false;
                        break;
                    }
                }
                if (valid)
                    snprintf(installed_version, sizeof(installed_version),
                             "%s", candidate);
            }
        }
        fclose(file);
        return;
    }

    /* Older manual installs may not have version.txt yet. Seed it from this build. */
    file = fopen(version_path, "w");
    if (file) {
        fprintf(file, "%s\n", installed_version);
        fclose(file);
    }
}

static bool has_suffix(const char *name, const char *suffix);

static u32 read_be32(const unsigned char *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) |
           ((u32)p[2] << 8) | (u32)p[3];
}

/* Validate the U8 archive by reading each bounded structure from the file.
 * Never trust offsets from the archive to index a small stack buffer. */
static bool valid_u8_archive_file(FILE *file, long file_size, long archive_offset) {
    unsigned char archive_header[0x20];
    unsigned char root_node[12];
    u32 root_offset, header_size, data_offset, root_type, root_count;
    unsigned long long table_end;
    long remaining;

    if (!file || archive_offset < 0 || archive_offset > file_size)
        return false;
    remaining = file_size - archive_offset;
    if (remaining < (long)sizeof(archive_header) ||
        fseek(file, archive_offset, SEEK_SET) != 0 ||
        fread(archive_header, 1, sizeof(archive_header), file) != sizeof(archive_header))
        return false;
    if (read_be32(archive_header) != 0x55AA382D)
        return false;

    root_offset = read_be32(archive_header + 4);
    header_size = read_be32(archive_header + 8);
    data_offset = read_be32(archive_header + 12);
    if (root_offset < 0x20 || header_size < 12 ||
        root_offset > (u32)remaining ||
        header_size > (u32)remaining - root_offset ||
        data_offset < root_offset + header_size ||
        data_offset > (u32)remaining)
        return false;

    if ((unsigned long long)archive_offset + root_offset > (unsigned long long)LONG_MAX ||
        fseek(file, archive_offset + (long)root_offset, SEEK_SET) != 0 ||
        fread(root_node, 1, sizeof(root_node), file) != sizeof(root_node))
        return false;

    root_type = read_be32(root_node);
    root_count = read_be32(root_node + 8);
    table_end = (unsigned long long)root_offset +
                (unsigned long long)root_count * 12ULL;
    if ((root_type >> 24) != 1 || (root_type & 0x00FFFFFF) != 0 ||
        root_count == 0 ||
        table_end > (unsigned long long)root_offset + header_size)
        return false;

    return true;
}

static bool is_valid_channel_app(const char *path) {
    FILE *file;
    unsigned char header[0x1000];
    size_t got;
    long file_size;
    bool has_imet = false, has_u8 = false;

    if (!path || !has_suffix(path, ".app"))
        return false;
    file = fopen(path, "rb");
    if (!file)
        return false;
    if (fseek(file, 0, SEEK_END) != 0 ||
        (file_size = ftell(file)) < 0x100 ||
        fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }
    got = fread(header, 1, sizeof(header), file);
    if (ferror(file) || got < 0x100) {
        fclose(file);
        return false;
    }

    has_imet = (got >= 0x44 && !memcmp(header + 0x40, "IMET", 4)) ||
               (got >= 0x84 && !memcmp(header + 0x80, "IMET", 4));
    if (!has_imet) {
        fclose(file);
        return false;
    }

    for (size_t i = 0x100; i + 4 <= got; ++i) {
        if (read_be32(header + i) == 0x55AA382D &&
            valid_u8_archive_file(file, file_size, (long)i)) {
            has_u8 = true;
            break;
        }
    }
    fclose(file);
    return has_u8;
}

static bool make_directory_if_needed(const char *path) {
    struct stat st;
    if (mkdir(path, 0777) == 0) return true;
    if (errno == EEXIST && stat(path, &st) == 0 && S_ISDIR(st.st_mode))
        return true;
    return false;
}

static bool ensure_output_parent(const char *output_path) {
    char parent[PATH_SIZE];
    char *device_end;
    char *slash;
    if (!output_path || strlen(output_path) >= sizeof(parent))
        return false;
    if (strncmp(output_path, "sd:/", 4) && strncmp(output_path, "usb1:/", 6))
        return false;
    snprintf(parent, sizeof(parent), "%s", output_path);
    slash = strrchr(parent, '/');
    if (!slash) return false;
    *slash = 0;
    if (!strcmp(parent, "sd:") || !strcmp(parent, "usb1:"))
        return true;
    device_end = strstr(parent, ":/");
    if (!device_end) return false;
    device_end += 2;
    for (char *p = device_end; *p; ++p) {
        if (*p == '/') {
            *p = 0;
            if (!make_directory_if_needed(parent)) {
                *p = '/';
                return false;
            }
            *p = '/';
        }
    }
    return make_directory_if_needed(parent);
}

static bool valid_export_path(const char *path) {
    const char *relative;
    size_t length;
    if (!path) return false;
    length = strlen(path);
    if (length < 8 || length >= PATH_SIZE ||
        (strncmp(path, "sd:/", 4) && strncmp(path, "usb1:/", 6)))
        return false;
    relative = path + (path[0] == 's' ? 4 : 6);
    if (!*relative || relative[strlen(relative) - 1] == '/')
        return false;

    while (*relative) {
        const char *start = relative;
        size_t component_length;
        while (*relative && *relative != '/') {
            unsigned char ch = (unsigned char)*relative;
            if (ch < 0x20 || ch == 0x7F || strchr("\\\\:*?\"<>|", ch))
                return false;
            ++relative;
        }
        component_length = (size_t)(relative - start);
        if (component_length == 0 ||
            (component_length == 1 && start[0] == '.') ||
            (component_length == 2 && start[0] == '.' && start[1] == '.') ||
            start[component_length - 1] == '.' ||
            start[component_length - 1] == ' ')
            return false;
        if (*relative == '/') {
            ++relative;
            if (!*relative || *relative == '/')
                return false;
        }
    }
    return true;
}

static const char *export_channel_project(void) {
    char output[PATH_SIZE], manifest_path[PATH_SIZE];
    char temp_output[PATH_SIZE], temp_manifest[PATH_SIZE];
    FILE *app_file = NULL, *app_output = NULL, *manifest = NULL;
    bool copied = false, manifest_ok = false;
    struct stat existing;
    long app_length;

    if (!target_selected || !selected_target[0])
        return "Select a Homebrew app first.";
    if (console_target < 0)
        return "Console type is unknown. Press 1 to choose Wii or vWii.";
    if (!selected_app_file[0] || !output_app_path[0])
        return "Choose a banner .app file and export path first.";
    if (!is_valid_channel_app(selected_app_file))
        return "Selected .app is not a valid IMET/U8 channel banner file.";
    if (!has_suffix(output_app_path, ".app") || !valid_export_path(output_app_path))
        return "Use a valid sd:/ or usb1:/ path ending in .app.";
    snprintf(output, sizeof(output), "%s", output_app_path);
    if (!strcasecmp(selected_app_file, output))
        return "Choose a different export path so the source banner is preserved.";
    {
        const size_t output_length = strlen(output);
        const size_t manifest_suffix_length = sizeof(".txt") - 1;
        const size_t temporary_suffix_length = sizeof(".wcc-tmp") - 1;
        if (output_length > sizeof(manifest_path) - manifest_suffix_length - 1 ||
            output_length > sizeof(temp_output) - temporary_suffix_length - 1 ||
            output_length + manifest_suffix_length >
                sizeof(temp_manifest) - temporary_suffix_length - 1)
            return "Export path is too long for temporary project files.";
        memcpy(manifest_path, output, output_length);
        memcpy(manifest_path + output_length, ".txt", manifest_suffix_length + 1);
        memcpy(temp_output, output, output_length);
        memcpy(temp_output + output_length, ".wcc-tmp", temporary_suffix_length + 1);
        memcpy(temp_manifest, manifest_path, output_length + manifest_suffix_length);
        memcpy(temp_manifest + output_length + manifest_suffix_length,
               ".wcc-tmp", temporary_suffix_length + 1);
    }

    {
        int output_result = stat(output, &existing);
        int output_error = errno;
        int manifest_result = stat(manifest_path, &existing);
        int manifest_error = errno;
        if (output_result == 0 || manifest_result == 0)
            return "An export with that name already exists. Choose another filename.";
        if ((output_result != 0 && output_error != ENOENT) ||
            (manifest_result != 0 && manifest_error != ENOENT))
            return "Could not safely check whether the export path is available.";
    }
    if (!ensure_output_parent(output))
        return "Could not create the output folder on that device.";

    app_file = fopen(selected_app_file, "rb");
    if (!app_file)
        return "Could not open the selected banner .app.";
    if (fseek(app_file, 0, SEEK_END) != 0 ||
        (app_length = ftell(app_file)) < 0x644 ||
        fseek(app_file, 0, SEEK_SET) != 0) {
        fclose(app_file);
        return "Selected .app has an unsupported size or cannot be read.";
    }

    if (stat(temp_output, &existing) == 0 || stat(temp_manifest, &existing) == 0)
        return "Temporary export files already exist; remove them or choose another name.";
    app_output = fopen(temp_output, "wb");
    if (!app_output) {
        fclose(app_file);
        return "Could not create a temporary banner export.";
    }
    copied = copy_stream_exact(app_file, app_output, (unsigned long)app_length);
    if (fclose(app_file) != 0) copied = false;
    app_file = NULL;
    if (fclose(app_output) != 0) copied = false;
    app_output = NULL;
    if (!copied) {
        remove(temp_output);
        return "Could not export and verify the complete banner .app.";
    }

    manifest = fopen(temp_manifest, "w");
    if (!manifest) {
        remove(temp_output);
        return "Could not create a temporary channel project manifest.";
    }
    manifest_ok = fprintf(manifest,
            "Wii Channel Creator project export\n"
            "Format: WCC-PROJECT-1\n"
            "Console target: %s\n"
            "Forwarder target: %s\n"
            "Channel title: %s\n"
            "Banner app: %s\n"
            "Note: this is banner content and target metadata, not an installable WAD.\n",
            console_target ? "Wii U vWii" : "Nintendo Wii",
            selected_target, selected_app_title, selected_app_file) >= 0;
    if (ferror(manifest)) manifest_ok = false;
    if (fclose(manifest) != 0) manifest_ok = false;
    manifest = NULL;
    if (!manifest_ok) {
        remove(temp_output);
        remove(temp_manifest);
        return "Could not finish writing the channel project manifest.";
    }

    if (rename(temp_output, output) != 0) {
        remove(temp_output);
        remove(temp_manifest);
        return "Could not move the completed banner into its final location.";
    }
    if (rename(temp_manifest, manifest_path) != 0) {
        remove(output);
        remove(temp_manifest);
        return "Could not move the completed project manifest into its final location.";
    }

    snprintf(export_status, sizeof(export_status),
             "Exported banner app and target manifest: %.72s", output);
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

static bool join_path(char *out, size_t out_size,
                       const char *base, const char *leaf) {
    if (!out || !out_size || !base || !leaf)
        return false;
    size_t base_len = strlen(base);
    size_t leaf_len = strlen(leaf);
    if (base_len == 0)
        return false;
    size_t separator = base[base_len - 1] == '/' ? 0 : 1;
    if (base_len + separator + leaf_len + 1 > out_size)
        return false;
    memcpy(out, base, base_len);
    if (separator)
        out[base_len++] = '/';
    memcpy(out + base_len, leaf, leaf_len + 1);
    return true;
}

static void open_folder_details(const BrowserEntry *entry) {
    detail_mode = entry->is_homebrew ? 1 : 2;
    memcpy(detail_path, entry->path, strlen(entry->path) + 1);
    snprintf(detail_title, sizeof(detail_title), "%.127s", entry->name);
    if (detail_mode == 1) {
        char meta_path[PATH_SIZE];
        if (!join_path(meta_path, sizeof(meta_path), entry->path, "meta.xml")) {
            snprintf(detail_line1, sizeof(detail_line1), "Path is too long.");
            return;
        }
        read_xml_tag(meta_path, "coder", detail_line1, sizeof(detail_line1));
        read_xml_tag(meta_path, "version", detail_line2, sizeof(detail_line2));
        read_xml_tag(meta_path, "short_description", detail_line3, sizeof(detail_line3));
        read_xml_tag(meta_path, "long_description", detail_line4, sizeof(detail_line4));
    } else {
        char manifest_path[PATH_SIZE];
        if (!join_path(manifest_path, sizeof(manifest_path), entry->path, "project.json")) {
            snprintf(detail_line1, sizeof(detail_line1), "Path is too long.");
            return;
        }
        read_json_string(manifest_path, "project_name", detail_line1, sizeof(detail_line1));
        read_json_string(manifest_path, "created_utc", detail_line2, sizeof(detail_line2));
        read_json_string(manifest_path, "status", detail_line3, sizeof(detail_line3));
        snprintf(detail_line4, sizeof(detail_line4), "Open this folder to browse its prepared assets.");
    }
}

static void scan_directory(void);

static const char *forwarder_relative_path(const char *full_path) {
    if (!full_path)
        return "";
    if (!strncmp(full_path, "sd:/", 4))
        return full_path + 4;
    if (!strncmp(full_path, "usb1:/", 6))
        return full_path + 6;
    return full_path;
}

static bool has_file(const char *folder, const char *name) {
    char p[PATH_SIZE];
    struct stat st;
    size_t length = strlen(folder);
    if (length == 0 || length + strlen(name) + 2 >= sizeof(p)) return false;
    if (!join_path(p, sizeof(p), folder, name))
        return false;
    return stat(p, &st) == 0 && !S_ISDIR(st.st_mode);
}

static bool is_valid_homebrew_folder(const char *folder) {
    const bool executable = has_file(folder, "boot.dol") ||
                            has_file(folder, "boot.elf");
    return executable && has_file(folder, "meta.xml") &&
           has_file(folder, "icon.png");
}

static const char *device_root_for_path(const char *path) {
    if (!strncmp(path, "sd:/", 4)) return "sd:/";
    if (!strncmp(path, "usb1:/", 6) || !strncmp(path, "usb:/", 5)) return "usb1:/";
    return "sd:/";
}

static void begin_app_template_picker(void) {
    app_picker_mode = true;
    creation_mode = false;
    detail_mode = 0;
    preview_active = false;
    selected_app_file[0] = 0;
    selected_app_title[0] = 0;
    output_app_path[0] = 0;
    snprintf(current_path, sizeof(current_path), "%s",
             selected_target_device);
    snprintf(device_name, sizeof(device_name), "%s",
             !strncmp(current_path, "sd:/", 4) ? "SD CARD" : "USB DEVICE");
    scan_directory();
    snprintf(status_text, sizeof(status_text),
             "Choose a .app banner file to export.");
}

/* Read the English IMET title from a channel .app. Fall back to its filename. */
static void read_app_title(const char *path, char *out, size_t out_size) {
    FILE *file;
    unsigned char header[0x200];
    long imet = -1;
    size_t got;
    size_t used = 0;
    if (!out || out_size == 0) return;
    out[0] = 0;
    file = fopen(path, "rb");
    if (!file) return;
    got = fread(header, 1, sizeof(header), file);
    fclose(file);
    if (got >= 0x60 && !memcmp(header + 0x40, "IMET", 4)) imet = 0x40;
    if (got >= 0xA0 && !memcmp(header + 0x80, "IMET", 4)) imet = 0x80;
    if (imet >= 0) {
        /* IMET names start 0x1c bytes after the magic; English is slot 1. */
        size_t start = (size_t)imet + 0x1c + 84;
        for (size_t i = 0; i < 42 && start + i * 2 + 1 < got; ++i) {
            unsigned int ch = ((unsigned int)header[start + i*2] << 8) |
                               header[start + i*2 + 1];
            if (ch == 0) break;
            if (ch < 0x20 || ch > 0x7e) {
                if (used + 1 < out_size) out[used++] = '_';
            } else if (used + 1 < out_size) {
                out[used++] = (char)ch;
            }
        }
    }
    if (used == 0) {
        const char *base = strrchr(path, '/');
        base = base ? base + 1 : path;
        snprintf(out, out_size, "%s", base);
        char *dot = strrchr(out, '.');
        if (dot && !strcasecmp(dot, ".app")) *dot = 0;
    } else {
        out[used] = 0;
    }
    /* Keep output filenames portable on FAT filesystems. */
    for (size_t i = 0; out[i]; ++i) {
        if (strchr("\\\\/:*?\"<>|", out[i])) out[i] = '_';
    }
    while (out[0] == ' ' || out[0] == '.') memmove(out, out + 1, strlen(out));
    if (!out[0]) snprintf(out, out_size, "Channel");
}

static void select_app_template(const char *path) {
    if (!is_valid_channel_app(path)) {
        snprintf(status_text, sizeof(status_text),
                 "Invalid .app: expected IMET metadata and a U8 banner archive.");
        return;
    }
    snprintf(selected_app_file, sizeof(selected_app_file), "%s", path);
    read_app_title(path, selected_app_title, sizeof(selected_app_title));
    snprintf(output_app_path, sizeof(output_app_path), "%sprojects/%s.app",
             device_root_for_path(path), selected_app_title);
    app_picker_mode = false;
    creation_mode = true;
    snprintf(export_status, sizeof(export_status),
             "Banner: %.70s. Choose an export path, then export the project.",
             selected_app_title);
    wcc_gui_keyboard_open(output_app_path);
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
    scan_truncated = false;
    dir = opendir(current_path);
    if (!dir) {
        snprintf(status_text, sizeof(status_text), "Cannot open %.100s", current_path);
        return;
    }
    while ((de = readdir(dir)) != NULL) {
        BrowserEntry *item;
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (!show_hidden && de->d_name[0] == '.') continue;
        if (entry_count >= MAX_ITEMS) {
            scan_truncated = true;
            break;
        }
        item = &entries[entry_count];
        memset(item, 0, sizeof(*item));
        snprintf(item->name, sizeof(item->name), "%s", de->d_name);
        if (!join_path(item->path, sizeof(item->path), current_path, de->d_name))
            continue;
        if (stat(item->path, &st) != 0)
            continue;
        item->is_dir = S_ISDIR(st.st_mode);
        if (item->is_dir) {
            item->is_project = has_file(item->path, "project.json");
            item->is_homebrew = is_valid_homebrew_folder(item->path);
        }
        entry_count++;
    }
    closedir(dir);
    qsort(entries, entry_count, sizeof(BrowserEntry), compare_entries);
    snprintf(status_text, sizeof(status_text), "%d items%s", entry_count,
             scan_truncated ? " (more items not shown)" : "");
}

static void go_up(void) {
    size_t len = strlen(current_path);
    char *last;
    if (!strcmp(current_path, "sd:/") || !strcmp(current_path, "usb1:/")) return;
    while (len > 4 && current_path[len-1] == '/') current_path[--len] = 0;
    last = strrchr(current_path, '/');
    if (last && last >= current_path + 4) last[1] = 0;
    else snprintf(current_path, sizeof(current_path), "%s", current_path[0] == 's' ? "sd:/" : "usb1:/");
    scan_directory();
}

static void switch_device(void) {
    if (!strncmp(current_path, "sd:/", 4)) {
        snprintf(current_path, sizeof(current_path), "usb1:/");
        snprintf(device_name, sizeof(device_name), "USB DEVICE");
    } else {
        snprintf(current_path, sizeof(current_path), "sd:/");
        snprintf(device_name, sizeof(device_name), "SD CARD");
    }
    scan_directory();
}

static void enter_selected(void) {
    if (entry_count <= 0) return;
    if (entries[selected].is_dir) {
        if (app_picker_mode) {
            snprintf(current_path, sizeof(current_path), "%s", entries[selected].path);
            scan_directory();
            return;
        }
        if (entries[selected].is_homebrew || entries[selected].is_project) {
            open_folder_details(&entries[selected]);
            snprintf(status_text, sizeof(status_text), "%s details",
                     entries[selected].is_homebrew ? "Homebrew app" : "Project");
            return;
        }
        snprintf(current_path, sizeof(current_path), "%s", entries[selected].path);
        snprintf(status_text, sizeof(status_text), "Opened folder");
        scan_directory();
    } else if (app_picker_mode) {
        if (has_suffix(entries[selected].name, ".app")) {
            select_app_template(entries[selected].path);
        } else {
            snprintf(status_text, sizeof(status_text),
                     "Select a banner-content .app file.");
        }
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
    } else if (has_suffix(entries[selected].name, ".dol") ||
               has_suffix(entries[selected].name, ".elf")) {
        snprintf(selected_target_device, sizeof(selected_target_device), "%s",
                 device_root_for_path(entries[selected].path));
        snprintf(selected_target, sizeof(selected_target), "%s",
                 forwarder_relative_path(entries[selected].path));
        snprintf(selected_target_name, sizeof(selected_target_name),
                 "Target: %.110s", entries[selected].name);
        target_selected = true;
        begin_app_template_picker();
    } else {
        snprintf(status_text, sizeof(status_text), "Selected: %.100s", entries[selected].name);
    }
}

static void draw_text(int x, int y, unsigned size, u32 color, const char *text) {
    wcc_gui_draw_text(x, y, size, color, text);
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
        wcc_gui_draw_rect(x, y, w, h, color, 1);
        return;
    }
    wcc_gui_draw_rect(x + radius, y, w - radius * 2, h, color, 1);
    wcc_gui_draw_rect(x, y + radius, w, h - radius * 2, color, 1);
    wcc_gui_draw_circle(x + radius, y + radius, radius, color);
    wcc_gui_draw_circle(x + w - radius, y + radius, radius, color);
    wcc_gui_draw_circle(x + radius, y + h - radius, radius, color);
    wcc_gui_draw_circle(x + w - radius, y + h - radius, radius, color);
}

static void draw_panel(int x, int y, int w, int h);

void wcc_draw_panel(int x, int y, int width, int height) {
    draw_panel(x, y, width, height);
}

static void draw_gradient_header(void);

void wcc_draw_header_background(void) {
    draw_gradient_header();
}

static void draw_gradient_header(void) {
    int y;
    for (y = 0; y < 70; y++) {
        int g = 151 - (y * 49 / 70);
        int b = 211 - (y * 48 / 70);
        wcc_gui_draw_rect(0, y, 640, 1, RGBA(0, g, b, 255), 1);
    }
    wcc_gui_draw_rect(0, 68, 640, 2, RGBA(255, 255, 255, 130), 1);
}

static void draw_panel(int x, int y, int w, int h) {
    draw_round_rect(x, y, w, h, 12, C_BORDER);
    draw_round_rect(x + 2, y + 2, w - 4, h - 4, 10, C_WHITE);
}

static int home_menu_anim = 0;       /* 0..50, matching WiiXplorer's effect duration */
static bool home_menu_closing = false;
static bool exit_requested = false;

#define HOME_ANIM_FRAMES 20
#define HOME_TOP_H 112
#define HOME_BUTTON_W 248
#define HOME_BUTTON_H 112

static void draw_home_texture_alpha(GRRLIB_texImg *texture, f32 x, f32 y,
                                    f32 scale, u8 alpha) {
    if (texture && texture->data)
        wcc_gui_draw_texture(texture, x, y, scale, scale, alpha);
}

static void draw_home_menu_background(void) {
    const f32 t = (f32)home_menu_anim / (f32)HOME_ANIM_FRAMES;
    const f32 top_y = -HOME_TOP_H + HOME_TOP_H * t;
    const f32 bottom_y = 480.0f - HOME_TOP_H * t;
    const int alpha = (int)(255.0f * t);
    WPADData *pointer = WPAD_Data(0);
    const bool pointer_valid = pointer && pointer->ir.valid;
    const bool top_hover = pointer_valid && pointer->ir.x >= 0 &&
                           pointer->ir.x < 640 && pointer->ir.y >= 0 &&
                           pointer->ir.y < 112;
    const bool bottom_hover = pointer_valid && pointer->ir.x >= 0 &&
                              pointer->ir.x < 640 && pointer->ir.y >= 368 &&
                              pointer->ir.y < 480;
    const char *heading = "Home Menu";

    if (home_menu_page == 1)
        heading = "Return to";
    else if (home_menu_page == 2)
        heading = "Power";

    wcc_gui_draw_rect(0, 0, 640, 480,
                     RGBA(0, 0, 0, (u8)(105.0f * t)), 1);
    {
        GRRLIB_texImg *top = top_hover && hm_top_over ? hm_top_over : hm_top;
        GRRLIB_texImg *bottom = bottom_hover && hm_bottom_over ? hm_bottom_over : hm_bottom;
        /* WiiXplorer's original HOME strips are 768px wide on a 640px
         * framebuffer. Center them at -64px; drawing at x=0 crops the right
         * side and makes the HOME artwork visibly misaligned. */
        if (top)
            draw_home_texture_alpha(top, -64.0f, top_y, 1.0f, (u8)alpha);
        else {
            wcc_gui_draw_rect(0, top_y, 640, HOME_TOP_H,
                              RGBA(20, 80, 125, alpha), 1);
            wcc_gui_draw_rect(0, top_y + HOME_TOP_H - 3, 640, 3,
                              RGBA(235, 248, 255, alpha), 1);
        }
        if (bottom)
            draw_home_texture_alpha(bottom, -64.0f, bottom_y, 1.0f, (u8)alpha);
        else {
            wcc_gui_draw_rect(0, bottom_y, 640, HOME_TOP_H,
                              RGBA(20, 80, 125, alpha), 1);
            wcc_gui_draw_rect(0, bottom_y, 640, 3,
                              RGBA(235, 248, 255, alpha), 1);
        }
    }
    draw_text(30, (int)(40 - 24 * (1.0f - t)), 40,
              RGBA(255, 255, 255, alpha), heading);

}

static void draw_home_menu_foreground(void) {
    const f32 t = (f32)home_menu_anim / (f32)HOME_ANIM_FRAMES;
    const int alpha = (int)(255.0f * t);
    int i;
    if (hm_wiimote) {
        /* The original Wii remote artwork is 88x344. Center it vertically
         * in the 480px view instead of starting at y=232 (which clipped its
         * lower 96px off-screen). */
        draw_home_texture_alpha(hm_wiimote, 45.0f,
                                120.0f + 112.0f * (1.0f - t),
                                1.0f, (u8)alpha);
    } else {
        wcc_gui_draw_rect(58, 134 + (int)(112.0f * (1.0f - t)),
                          62, 112, RGBA(225, 238, 247, alpha), 1);
        wcc_gui_draw_rect(77, 142 + (int)(112.0f * (1.0f - t)),
                          24, 54, RGBA(35, 100, 145, alpha), 1);
    }
    for (i = 0; i < 4; ++i) {
        int x = 168 + i * 108;
        int battery_x = 204 + i * 108;
        int level = 0;
        bool connected = WPAD_Probe(i, NULL) == WPAD_ERR_NONE;
        if (connected) {
            level = WPAD_BatteryLevel(i) * 4 / 100;
            if (level > 4) level = 4;
        }
        draw_text(x, (int)(392 + 112.0f * (1.0f - t)), 28,
                  RGBA(255, 255, 255, connected ? alpha : alpha / 2),
                  i == 0 ? "P1" : i == 1 ? "P2" : i == 2 ? "P3" : "P4");
        if (hm_battery_bar)
            draw_home_texture_alpha(hm_battery_bar, (f32)battery_x,
                                    388.0f + 112.0f * (1.0f - t),
                                    1.0f, (u8)(connected ? alpha : alpha / 2));
        else
            wcc_gui_draw_rect(battery_x, 392 + (int)(112.0f * (1.0f - t)),
                              38, 10, RGBA(220, 240, 250, connected ? alpha : alpha / 2), 1);
        if (hm_battery)
            draw_home_texture_alpha(hm_battery, (f32)(battery_x + 2),
                                    384.0f + 112.0f * (1.0f - t),
                                    1.0f, (u8)(connected ? alpha : alpha / 2));
        else
            wcc_gui_draw_rect(battery_x + 2, 386 + (int)(112.0f * (1.0f - t)),
                              30, 20, RGBA(245, 250, 255, connected ? alpha : alpha / 2), 1);
        if (connected && level > 0) {
            wcc_gui_draw_rect(battery_x + 12,
                             (int)(394 + 112.0f * (1.0f - t)),
                             level * 5, 5, RGBA(75, 210, 110, alpha), 1);
        }
    }
}

static void draw_home_menu_button(int index) {
    const f32 t = (f32)home_menu_anim / (f32)HOME_ANIM_FRAMES;
    const f32 top_y = -HOME_TOP_H + HOME_TOP_H * t;
    const int alpha = (int)(255.0f * t);
    const int left_x = 56;
    const int right_x = 336;
    const int button_y = 184;
    const int close_x = 436;
    const int close_y = 30;
    WPADData *pointer = WPAD_Data(0);
    const bool pointer_valid = pointer && pointer->ir.valid;
    const char *left_label = "Menu";
    const char *right_label = "Shutdown";
    f32 left_scale;
    f32 right_scale;

    if (home_menu_page == 1) {
        left_label = "Homebrew";
        right_label = "Wii Menu";
    } else if (home_menu_page == 2) {
        left_label = "Standby";
        right_label = "Idle";
    }

    if (index == 2) {
        if (hm_close)
            draw_home_texture_alpha(hm_close, (f32)close_x, top_y + close_y,
                                    1.0f, (u8)alpha);
        else
            wcc_gui_draw_rect(close_x, (int)(top_y + close_y),
                              184, 56, RGBA(245, 250, 255, alpha), 1);
        draw_text(close_x + 55, (int)(top_y + close_y + 17), 28,
                  RGBA(35, 35, 35, alpha), "Close");
        return;
    }

    const bool left_hover = pointer_valid && pointer->ir.x >= left_x &&
                            pointer->ir.x < left_x + HOME_BUTTON_W &&
                            pointer->ir.y >= button_y &&
                            pointer->ir.y < button_y + HOME_BUTTON_H;
    const bool right_hover = pointer_valid && pointer->ir.x >= right_x &&
                             pointer->ir.x < right_x + HOME_BUTTON_W &&
                             pointer->ir.y >= button_y &&
                             pointer->ir.y < button_y + HOME_BUTTON_H;
    left_scale = (home_menu_selection == 0 || left_hover) ? 1.04f : 1.0f;
    right_scale = (home_menu_selection == 1 || right_hover) ? 1.04f : 1.0f;

    if (index == 0) {
        if (hm_button) {
            draw_home_texture_alpha(hm_button,
                left_x + HOME_BUTTON_W * (1.0f - left_scale) * 0.5f,
                button_y + HOME_BUTTON_H * (1.0f - left_scale) * 0.5f,
                left_scale, (u8)alpha);
        } else {
            wcc_gui_draw_rect(left_x, button_y, HOME_BUTTON_W, HOME_BUTTON_H,
                              RGBA(245, 250, 255, alpha), 1);
            wcc_gui_draw_rect(left_x, button_y, HOME_BUTTON_W, 4,
                              RGBA(0, 125, 195, alpha), 1);
        }
        draw_text(left_x + (home_menu_page == 0 ? 83 : 45),
                  button_y + 42, 28, RGBA(35, 35, 35, alpha), left_label);
    } else if (index == 1) {
        if (hm_button) {
            draw_home_texture_alpha(hm_button,
                right_x + HOME_BUTTON_W * (1.0f - right_scale) * 0.5f,
                button_y + HOME_BUTTON_H * (1.0f - right_scale) * 0.5f,
                right_scale, (u8)alpha);
        } else {
            wcc_gui_draw_rect(right_x, button_y, HOME_BUTTON_W, HOME_BUTTON_H,
                              RGBA(245, 250, 255, alpha), 1);
            wcc_gui_draw_rect(right_x, button_y, HOME_BUTTON_W, 4,
                              RGBA(0, 125, 195, alpha), 1);
        }
        draw_text(right_x + (home_menu_page == 0 ? 63 : 42),
                  button_y + 42, 28, RGBA(35, 35, 35, alpha), right_label);
    }
}

void wcc_draw_home_menu_overlay(void) {
    if (home_menu_open)
        draw_home_menu_background();
}

void wcc_draw_home_menu_foreground(void) {
    if (home_menu_open)
        draw_home_menu_foreground();
}

void wcc_draw_home_menu_button(int index) {
    if (home_menu_open)
        draw_home_menu_button(index);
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
            exit_requested = true;
            close_home_menu();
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

    /* Persistent application chrome: render independently of the active view. */
    wcc_gui_draw_rect(0, 70, 640, 1, C_BORDER, 1);
    draw_text(24, 20, 23, C_WHITE, "Wii Channel Creator");
    draw_text(440, 24, 12, C_WHITE, active_tab == 0 ? "BROWSER" : "ABOUT");
    wcc_gui_draw_rect(420, 16, 1, 38, RGBA(255, 255, 255, 100), 1);
    if (!detail_mode && !creation_mode && !preview_active) {
        wcc_gui_draw_rect(0, 72, 640, 72, RGBA(241, 248, 252, 255), 1);
        draw_text(28, 86, 11, C_MUTED,
                  app_picker_mode ? "SELECT BANNER CONTENT" : "DEVICE BROWSER");
        draw_text(28, 106, 17, C_NAVY,
                  app_picker_mode ? "Choose a banner .app" :
                  (!strncmp(current_path, "sd:/", 4) ? "SD CARD" : "USB DEVICE"));
        draw_wrapped_text(28, 128, 9, C_MUTED, current_path, 90, 1);
        wcc_gui_draw_rect(470, 84, 142, 42, C_BORDER, 1);
        wcc_gui_draw_rect(472, 86, 138, 38, C_WHITE, 1);
        draw_text(483, 98, 11, C_BLUE,
                  active_tab == 0 ? "A  OPEN     1  DEVICE" : "B  BACK");
    }

    if (detail_mode != 0) {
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
            draw_text(42, 393, 11, C_BLUE, "A  Select as project target");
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
        draw_text(42, 111, 20, C_NAVY, "Export channel project");
        draw_text(42, 151, 12, C_MUTED, "Selected Homebrew application");
        draw_wrapped_text(42, 174, 13, C_TEXT, selected_target, 72, 2);
        draw_text(42, 226, 12, C_MUTED, "Channel target");
        draw_text(190, 226, 14, C_TEXT, console_target < 0 ? "Not detected - press 1 to choose" :
                  (console_target ? "Wii U (vWii)" : "Nintendo Wii"));
        draw_text(42, 260, 12, C_MUTED, "Forwarder target");
        draw_wrapped_text(190, 260, 11, C_BLUE, selected_target, 54, 1);
        draw_text(42, 300, 12, C_MUTED, "Selected banner-content .app");
        draw_wrapped_text(42, 320, 11, C_TEXT,
                          selected_app_file[0] ? selected_app_file : "No .app selected",
                          82, 2);
        draw_text(350, 266, 12, C_MUTED, "OUTPUT .APP PATH - SELECT TO EDIT");
        /* Clearly outlined editable field in the right column. */
        wcc_gui_draw_rect(346, 284, 270, 58, C_BORDER, 1);
        wcc_gui_draw_rect(349, 287, 264, 52, C_WHITE, 1);
        draw_wrapped_text(358, 300, 11, C_BLUE,
                          output_app_path[0] ? output_app_path : "Tap here to choose a save path",
                          43, 2);
        draw_wrapped_text(42, 410, 10, C_MUTED, export_status, 92, 1);
    } else if (preview_active && preview_texture) {
        draw_text(38, 103, 15, C_NAVY, "Image preview");
        draw_text(38, 126, 10, C_MUTED, preview_path);
    } else if (active_tab == 1) {
        draw_text(45, 168, 19, C_NAVY, "About this application");
        draw_text(45, 208, 13, C_TEXT, "Browse SD and USB storage for Homebrew applications.");
        draw_text(45, 236, 13, C_TEXT, "Folders containing boot.dol or boot.elf are selectable.");
        draw_text(45, 264, 13, C_TEXT, "Choose a banner-content .app to export a project.");
        draw_text(45, 292, 13, C_TEXT, "USB storage is addressed as usb1:/.");
        draw_text(45, 344, 11, C_MUTED,
                  target_selected ? selected_target : "No Homebrew target selected.");
    } else if (!detail_mode && !creation_mode && !preview_active) {
        int row;
        draw_panel(18, 150, 604, 278);
        draw_text(34, 154, 10, C_MUTED,
                  app_picker_mode ? "BANNER CONTENT FILES" : "FILES AND APPLICATIONS");
        if (entry_count == 0) {
            draw_text(52, 220, 17, C_NAVY,
                      storage_ready ? "This folder is empty." : "Storage is unavailable.");
            draw_text(52, 250, 11, C_MUTED,
                      "Press 1 or - to switch between SD and USB.");
        }
        for (row = 0; row < VISIBLE_ROWS; ++row) {
            const int index = scroll_offset + row;
            const int y = LIST_TOP + row * ROW_H;
            char label[112];
            const char *kind;
            if (index >= entry_count)
                break;
            if (index == selected)
                wcc_gui_draw_rect(28, y, 584, ROW_H - 1,
                                  RGBA(213, 238, 251, 255), 1);
            else if ((row & 1) == 1)
                wcc_gui_draw_rect(28, y, 584, ROW_H - 1,
                                  RGBA(247, 251, 253, 255), 1);
            if (entries[index].is_dir)
                kind = entries[index].is_homebrew ? "[APP]" :
                       entries[index].is_project ? "[PROJECT]" : "[DIR]";
            else if (app_picker_mode && has_suffix(entries[index].name, ".app"))
                kind = "[BANNER]";
            else if (has_suffix(entries[index].name, ".png"))
                kind = "[IMAGE]";
            else
                kind = "[FILE]";
            snprintf(label, sizeof(label), "%s  %.88s", kind, entries[index].name);
            draw_text(40, y + 6, 12,
                      index == selected ? C_NAVY : C_TEXT, label);
            if (index == selected)
                wcc_gui_draw_rect(602, y + 5, 3, ROW_H - 11, C_BLUE, 1);
        }
        if (entry_count > VISIBLE_ROWS) {
            const int track_height = VISIBLE_ROWS * ROW_H - 8;
            const int thumb_height = track_height * VISIBLE_ROWS / entry_count;
            const int max_scroll = entry_count - VISIBLE_ROWS;
            const int thumb_y = LIST_TOP + 4 +
                (track_height - thumb_height) * scroll_offset / max_scroll;
            wcc_gui_draw_rect(615, LIST_TOP + 4, 3, track_height,
                              C_BORDER, 1);
            wcc_gui_draw_rect(613, thumb_y, 7, thumb_height, C_BLUE, 1);
        }
        wcc_gui_draw_rect(18, 434, 604, 28, RGBA(235, 244, 249, 255), 1);
        draw_text(28, 442, 10, C_MUTED, status_text);
        draw_text(500, 442, 10, C_BLUE,
                  app_picker_mode ? "A SELECT  B BACK" : "A OPEN  B UP");
    }
}

/* Kept outside the GUI tree so the pointer is always the topmost layer. */
static void draw_wii_pointer_overlay(void) {
    WPADData *wd = WPAD_Data(0);
    if (wd && wd->ir.valid) {
        if (wii_cursor && wii_cursor->data) {
            wcc_gui_draw_texture(wii_cursor, wd->ir.x - 12.0f, wd->ir.y - 10.0f,
                                 0.5f, 0.5f, 255);
        } else {
            const int x = (int)wd->ir.x;
            const int y = (int)wd->ir.y;
            wcc_gui_draw_rect(x - 1, y - 10, 3, 21, RGBA(255, 255, 255, 255), 1);
            wcc_gui_draw_rect(x - 10, y - 1, 21, 3, RGBA(255, 255, 255, 255), 1);
            wcc_gui_draw_rect(x, y, 1, 1, RGBA(0, 55, 95, 255), 1);
        }
    }
}


static void draw_update_popup(const wiiupdate_popup *popup) {
    int progress_width;
    if (!popup)
        return;

    /* Modal panel is drawn after the WiiXplorer frame and before the Wii pointer. */
    wcc_gui_draw_rect(0, 0, 640, 480, RGBA(0, 34, 58, 190), 1);
    wcc_gui_draw_rect(48, 142, 544, 196, C_BORDER, 1);
    wcc_gui_draw_rect(52, 146, 536, 188, C_WHITE, 1);

    wcc_gui_draw_text(78, 166, 19, C_NAVY,
                      popup->title ? popup->title : "Software update");
    draw_wrapped_text(78, 207, 12, C_TEXT, popup->text, 72, 2);
    if (popup->detail && popup->detail[0])
        draw_wrapped_text(78, 246, 10, C_MUTED, popup->detail, 86, 1);

    if (popup->progress >= 0) {
        progress_width = popup->progress;
        if (progress_width < 0) progress_width = 0;
        if (progress_width > 100) progress_width = 100;
        wcc_gui_draw_rect(78, 273, 484, 13, C_BORDER, 1);
        wcc_gui_draw_rect(80, 275, 480 * progress_width / 100, 9,
                         C_BLUE, 1);
    }

    if (popup->hint && popup->hint[0])
        wcc_gui_draw_text(78, 310, 11, C_BLUE, popup->hint);
}

static void draw_ui(void) {
    if (!update_modal_open)
        wcc_gui_update();
    wcc_gui_draw();
    if (update_modal_open)
        draw_update_popup(&update_popup);
    draw_wii_pointer_overlay();
    GRRLIB_Render();
}

static void pointer_action(float x, float y) {
    int row;
    if (creation_mode && x >= 346 && x <= 616 && y >= 284 && y <= 342) {
        wcc_gui_keyboard_open(output_app_path);
        return;
    }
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
    if (GRRLIB_Init() < 0) return 1;
    wcc_gui_init();
    WPAD_Init();
    PAD_Init();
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
    storage_ready = fatInitDefault();
    if (!storage_ready) {
        snprintf(status_text, sizeof(status_text), "Storage init failed. Check FAT32 SD/USB.");
    } else {
        snprintf(current_path, sizeof(current_path), "sd:/");
        snprintf(device_name, sizeof(device_name), "SD CARD");
        scan_directory();
        if (entry_count == 0) {
            snprintf(current_path, sizeof(current_path), "usb1:/");
            snprintf(device_name, sizeof(device_name), "USB DEVICE");
            scan_directory();
        }
    }

    if (storage_ready) {
        static const char *const update_files[] = {
            "boot.dol", "meta.xml", "icon.png", "version.txt", NULL
        };
        char runtime_app_path[256];
        if (argc > 0 && normalize_boot_path(argv[0], runtime_app_path,
                                            sizeof(runtime_app_path))) {
            WIIUPDATE_SetAppPath(runtime_app_path);
            WIIUPDATE_SetAssetName("WiiChannelCreator");
            WIIUPDATE_SetUpdateFiles(update_files);
            WIIUPDATE_SetUserAgent("WiiChannelCreator (https://github.com/MegaCode111REAL/Wii-Channel-Creator)");
            load_installed_version(runtime_app_path);
            updater_started = WIIUPDATE_Start("MegaCode111REAL",
                                              "Wii-Channel-Creator",
                                              installed_version) == 0;
        } else {
            snprintf(status_text, sizeof(status_text),
                     "Auto-updater unavailable: launch from an SD/USB boot.dol path.");
        }
    }

    while (SYS_MainLoop()) {
        WPAD_ScanPads();
        PAD_ScanPads();
        u32 down = WPAD_ButtonsDown(0);
        const u16 pad_down = PAD_ButtonsDown(0);
        WPADData *wd = WPAD_Data(0);
        if (pad_down & PAD_BUTTON_A) down |= WPAD_BUTTON_A;
        if (pad_down & PAD_BUTTON_B) down |= WPAD_BUTTON_B;
        if (pad_down & PAD_BUTTON_UP) down |= WPAD_BUTTON_UP;
        if (pad_down & PAD_BUTTON_DOWN) down |= WPAD_BUTTON_DOWN;
        if (pad_down & PAD_BUTTON_LEFT) down |= WPAD_BUTTON_LEFT;
        if (pad_down & PAD_BUTTON_RIGHT) down |= WPAD_BUTTON_RIGHT;
        if (pad_down & PAD_BUTTON_START) down |= WPAD_BUTTON_HOME;
        if (pad_down & PAD_BUTTON_X) down |= WPAD_BUTTON_PLUS;
        if (pad_down & PAD_BUTTON_Y) down |= WPAD_BUTTON_MINUS;

        if (updater_started) {
            int popup_state = WIIUPDATE_Popup(down, &update_popup);
            if (popup_state == WIIUPDATE_POPUP_EXIT) {
                update_modal_open = 0;
                break;
            }
            update_modal_open = popup_state == WIIUPDATE_POPUP_OPEN;
            if (update_modal_open) {
                draw_ui();
                update_modal_open = 0;
                continue;
            }
        }

        if (home_menu_open) {
            handle_home_menu_input(down, wd);
            update_home_menu_animation();
            draw_ui();
            if (exit_requested)
                break;
            continue;
        }

        if (wcc_gui_keyboard_active()) {
            int keyboard_result = wcc_gui_keyboard_poll(output_app_path,
                                                        sizeof(output_app_path));
            if (keyboard_result > 0) {
                creation_mode = true;
                snprintf(export_status, sizeof(export_status),
                         "Export path: %.110s. Press A to export the banner project.",
                         output_app_path);
            } else if (keyboard_result < 0) {
                app_picker_mode = true;
                creation_mode = false;
            }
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
                snprintf(export_status, sizeof(export_status), "Ready to export a %s banner project.",
                         console_target ? "vWii" : "Wii");
            } else if (!detail_mode && !preview_active) {
                switch_device();
            }
        }

        if (down & WPAD_BUTTON_B) {
            if (creation_mode) {
                creation_mode = false;
                app_picker_mode = true;
                snprintf(current_path, sizeof(current_path), "%s",
                         device_root_for_path(selected_app_file));
                scan_directory();
                snprintf(status_text, sizeof(status_text), "Choose a different .app template.");
            } else if (app_picker_mode) {
                app_picker_mode = false;
                target_selected = false;
                selected_target[0] = 0;
                snprintf(selected_target_device, sizeof(selected_target_device), "sd:/");
                selected_target_name[0] = 0;
                snprintf(current_path, sizeof(current_path), "%s",
                         device_root_for_path(current_path));
                scan_directory();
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
                       !strcmp(current_path, "usb1:/")) {
                switch_device();
            } else {
                go_up();
            }
        }

        if (creation_mode) {
            if ((down & WPAD_BUTTON_A) && wd && wd->ir.valid &&
                wd->ir.x >= 346 && wd->ir.x <= 616 &&
                wd->ir.y >= 284 && wd->ir.y <= 342) {
                wcc_gui_keyboard_open(output_app_path);
            } else if (down & WPAD_BUTTON_A) {
                const char *error = export_channel_project();
                if (error)
                    snprintf(export_status, sizeof(export_status), "Project export failed: %.150s", error);
            }
        } else if (detail_mode) {
            if (down & WPAD_BUTTON_A) {
                char executable[PATH_SIZE];
                if (!join_path(executable, sizeof(executable), detail_path,
                               has_file(detail_path, "boot.dol") ? "boot.dol" : "boot.elf")) {
                    snprintf(export_status, sizeof(export_status), "Homebrew path is too long.");
                    draw_ui();
                    continue;
                }

                snprintf(selected_target_device, sizeof(selected_target_device), "%s",
                         device_root_for_path(detail_path));
                snprintf(selected_target, sizeof(selected_target), "%s",
                         forwarder_relative_path(executable));
                snprintf(selected_target_name, sizeof(selected_target_name),
                         "Target: %.110s", detail_title);
                target_selected = true;
                detail_mode = 0;
                begin_app_template_picker();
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
                switch_device();
            }
        } else if (!preview_active && active_tab == 1 && (down & WPAD_BUTTON_A)) {
            active_tab = 0;
        }

        draw_ui();
    }

    if (updater_started) {
        WIIUPDATE_Cancel();
        WIIUPDATE_Wait(-1);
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
