// ux0:data/mgs2tps/config.txt: "name = number" lines, # starts a comment. Written with the defaults when there is none.
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include "plugin.h"

#define FOLDER "ux0:data/mgs2tps"
#define PATH   FOLDER "/config.txt"

static const struct {
    const char* name;
    int*        value;
    int         lo, hi;
    const char* help;
} setting[] = {
    { "view", &settings.view, 0, 2, "the view: 0 the game's cameras, 1 near, 2 far; the last one chosen in the game is kept here" },
    { "double_tap", &settings.double_tap, 0, 1, "1: a double tap in the middle of the screen changes the view" },
    { "stick_speed", &settings.speed, 1, 4, "how fast the right stick turns the view, 1 to 4" },
    { "invert_x", &settings.invert_x, 0, 1, "1: the right stick turns the other way" },
    { "invert_y", &settings.invert_y, 0, 1, "1: the right stick tilts the other way" },
    { "height", &settings.height, 0, 1, "0: the view follows his head, 1: smoothed" },
    { "follow", &settings.follow, 0, 1, "1: the view comes back behind him as he moves, 0: only the right stick turns it" },
    { "distance", &settings.distance, 0, 8000, "0: the view's own (near 2400, far 3300), else in millimetres" },
    { "swell", &settings.swell, 0, 1, "1: on the tanker, the view rises and falls with the sea, as the game's cameras do" },
    { "fps60", &settings.fps60, 0, 1, "1: every area runs at up to 60 frames a second when the console keeps up, 0: as the game chooses" },
    { "fps_min", &settings.fps_min, 0, 59, "with fps60: where the game would run under that many frames a second, a steady 30 instead; 0: never" },
    { "blade_triangle", &settings.blade, 0, 1, "1: with the blade, the right stick slashes while Triangle is held, and turns the view otherwise" },
    { "log", &settings.log, 0, 1, "1: writes " FOLDER "/log.txt" },
};
#define SETTING_COUNT (int)(sizeof(setting) / sizeof(setting[0]))

static int view_at = -1; // where the view's figure is in the file

static int Number(const char* t, int* value)
{
    int sign = 1, v = 0, digits = 0;
    while (*t == ' ' || *t == '\t' || *t == '=') {
        t++;
    }
    if (*t == '-') {
        sign = -1;
        t++;
    }
    for (; *t >= '0' && *t <= '9' && digits < 9; t++, digits++) {
        v = v * 10 + *t - '0';
    }
    *value = sign * v;
    return digits > 0;
}

static void Line(const char* text, const char* t)
{
    int i, n, v;
    while (*t == ' ' || *t == '\t') {
        t++;
    }
    for (i = 0; i < SETTING_COUNT; i++) {
        n = (int)sceClibStrnlen(setting[i].name, 32);
        if (sceClibStrncmp(t, setting[i].name, n) == 0 && (t[n] == ' ' || t[n] == '\t' || t[n] == '=') && Number(t + n, &v)) {
            *setting[i].value = v < setting[i].lo ? setting[i].lo : v > setting[i].hi ? setting[i].hi : v;
            if (setting[i].value == &settings.view) {
                for (t += n; *t < '0' || *t > '9'; t++) {
                }
                view_at = (int)(t - text);
                return;
            }
        }
    }
}

static void WriteDefaults(char* text, int room)
{
    SceUID file;
    int    size, i;

    sceIoMkdir(FOLDER, 0777);
    file = sceIoOpen(PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, 0666);
    if (file < 0) {
        return;
    }
    size = sceClibSnprintf(text, room, "# Third-person camera for Metal Gear Solid 2 (PS Vita HD Collection)\n");
    for (i = 0; i < SETTING_COUNT && size < room - 256; i++) {
        size += sceClibSnprintf(text + size, room - size, "\n# %s\n%s = %d\n", setting[i].help, setting[i].name, *setting[i].value);
    }
    sceIoWrite(file, text, size);
    sceIoClose(file);
}

void SettingsRead(void)
{
    static char text[4096];
    SceUID      file = sceIoOpen(PATH, SCE_O_RDONLY, 0);
    int         size, i, start;

    if (file < 0) {
        WriteDefaults(text, sizeof(text));
        file = sceIoOpen(PATH, SCE_O_RDONLY, 0);
        if (file < 0) {
            return;
        }
    }
    size = sceIoRead(file, text, sizeof(text) - 1);
    sceIoClose(file);
    size = size > 0 ? size : 0;
    text[size] = 0;
    for (i = start = 0; i <= size; i++) {
        if (text[i] == '\n' || text[i] == '\r' || text[i] == 0) {
            text[i] = 0;
            Line(text, text + start);
            start = i + 1;
        }
    }
}

// The view chosen in the game is the one at the next start: only its figure changes in the file.
void SettingsKeepView(void)
{
    char   figure = (char)('0' + settings.view);
    SceUID file;

    if (view_at < 0) {
        return;
    }
    file = sceIoOpen(PATH, SCE_O_WRONLY, 0);
    if (file >= 0) {
        sceIoLseek32(file, view_at, SCE_SEEK_SET);
        sceIoWrite(file, &figure, 1);
        sceIoClose(file);
    }
}
