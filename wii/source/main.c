#include <gccore.h>
#include <ogc/console.h>
#include <ogc/system.h>
#include <fat.h>
#include <wiiuse/wpad.h>
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>

#define MAX_ITEMS 100
#define PATH_LEN 256
typedef struct { char name[PATH_LEN]; char path[PATH_LEN]; int is_dir; } Entry;
static Entry items[MAX_ITEMS];
static int count, selected, scroll;
static char current_path[PATH_LEN] = "sd:/";
static char title[64] = "SD card";
static GXRModeObj *video_mode;

static void scan(void) {
    DIR *dir = opendir(current_path);
    struct dirent *entry;
    struct stat info;
    count = selected = scroll = 0;
    if (!dir) return;
    while ((entry = readdir(dir)) != NULL && count < MAX_ITEMS) {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        snprintf(items[count].name, PATH_LEN, "%s", entry->d_name);
        snprintf(items[count].path, PATH_LEN, "%s%s%s", current_path,
                 current_path[strlen(current_path)-1] == '/' ? "" : "/", entry->d_name);
        items[count].is_dir = stat(items[count].path, &info) == 0 && S_ISDIR(info.st_mode);
        count++;
    }
    closedir(dir);
}
static void draw(void) {
    console_clear();
    printf("\x1b[1;36mWII CHANNEL CREATOR\x1b[0m\n");
    printf("\x1b[2;36m============================================================\x1b[0m\n");
    printf("%s\n%s\n\n", title, current_path);
    printf("UP/DOWN Select   A Open folder   B Back/Change drive   HOME Exit\n\n");
    int end = scroll + 18;
    if (end > count) end = count;
    for (int n = scroll; n < end; n++)
        printf("%s %s %s\n", n == selected ? ">" : " ",
               items[n].is_dir ? "[DIR]" : "     ", items[n].name);
    if (!count) printf("(This folder is empty or unavailable.)\n");
    printf("\nOpen apps/ to browse Homebrew apps.\n");
    printf("Open wii-channel-creator/ to browse prepared media projects.\n");
    printf("No WAD installation or NAND writes are performed.\n");
}
int main(void) {
    VIDEO_Init(); WPAD_Init();
    video_mode = VIDEO_GetPreferredMode(NULL);
    void *xfb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(video_mode));
    console_init(xfb, 20, 20, video_mode->fbWidth, video_mode->xfbHeight,
                 video_mode->fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_Configure(video_mode); VIDEO_SetNextFramebuffer(xfb);
    VIDEO_SetBlack(FALSE); VIDEO_Flush(); VIDEO_WaitVSync();
    if (video_mode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();
    if (!fatInitDefault()) {
        printf("Could not initialise SD/USB storage.\nPress HOME to exit.");
        while (1) {
            WPAD_ScanPads();
            if (WPAD_ButtonsDown(0) & WPAD_BUTTON_HOME) break;
            VIDEO_WaitVSync();
        }
        return 0;
    }
    scan();
    if (!count) {
        strcpy(current_path, "usb:/");
        strcpy(title, "USB storage");
        scan();
    }
    while (1) {
        WPAD_ScanPads();
        u32 buttons = WPAD_ButtonsDown(0);
        if (buttons & WPAD_BUTTON_HOME) break;
        if ((buttons & WPAD_BUTTON_UP) && selected > 0) selected--;
        if ((buttons & WPAD_BUTTON_DOWN) && selected + 1 < count) selected++;
        if (selected < scroll) scroll = selected;
        if (selected >= scroll + 18) scroll = selected - 17;
        if (buttons & WPAD_BUTTON_B) {
            if (!strcmp(current_path, "sd:/")) {
                strcpy(current_path, "usb:/");
                strcpy(title, "USB storage");
            } else if (!strcmp(current_path, "usb:/")) {
                strcpy(current_path, "sd:/");
                strcpy(title, "SD card");
            } else {
                char *last = strrchr(current_path, '/');
                if (last && last > current_path + 4) *last = 0;
                else if (last) last[1] = 0;
                const char *base = strstr(current_path, "sd:/") == current_path ? "SD card" : "USB storage";
                snprintf(title, sizeof(title), "%s", base);
            }
            scan();
        }
        if ((buttons & WPAD_BUTTON_A) && count && items[selected].is_dir) {
            snprintf(current_path, sizeof(current_path), "%s", items[selected].path);
            snprintf(title, sizeof(title), "%s",
                     strstr(current_path, "wii-channel-creator") ?
                     "Prepared channel projects" :
                     strstr(current_path, "/apps") ? "Homebrew applications" : "Folder browser");
            scan();
        }
        draw();
        VIDEO_WaitVSync();
    }
    return 0;
}
