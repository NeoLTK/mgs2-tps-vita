// The console's side: the touch screen, and what goes to the card, written by a thread of its own rather than in the
// middle of a frame.
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/touch.h>
#include <stdarg.h>
#include "plugin.h"

#define LOG_PATH "ux0:data/mgs2tps/log.txt"
#define LOG_SIZE 4096 // a power of two

static char              log_text[LOG_SIZE];
static volatile unsigned log_in, log_out; // written by the game's thread, by the writer
static volatile int      view_changed;

void Log(const char* format, ...)
{
    char     text[256];
    va_list  args;
    int      length, i;
    unsigned in = log_in;

    if (!settings.log) {
        return;
    }
    va_start(args, format);
    length = sceClibVsnprintf(text, sizeof(text), format, args);
    va_end(args);
    length = length < 0 ? 0 : length < (int)sizeof(text) ? length : (int)sizeof(text) - 1;
    if (in + length - log_out > LOG_SIZE) {
        return; // the writer is behind: this one is lost
    }
    for (i = 0; i < length; i++) {
        log_text[(in + i) % LOG_SIZE] = text[i];
    }
    __sync_synchronize();
    log_in = in + length;
}

void KeepView(void) { view_changed = 1; }

static int Writer(SceSize size, void* args)
{
    int started = 0;

    (void)size;
    (void)args;
    for (;;) {
        unsigned out = log_out, in = log_in, run;
        sceKernelDelayThread(500 * 1000);
        if (view_changed) {
            view_changed = 0;
            SettingsKeepView();
        }
        if (in != out) {
            SceUID file = sceIoOpen(LOG_PATH, SCE_O_WRONLY | SCE_O_CREAT | (started ? SCE_O_APPEND : SCE_O_TRUNC), 0666);
            __sync_synchronize();
            for (; out != in; out += run) {
                run = LOG_SIZE - out % LOG_SIZE;
                run = run < in - out ? run : in - out;
                if (file >= 0) {
                    sceIoWrite(file, log_text + out % LOG_SIZE, run);
                }
            }
            if (file >= 0) {
                started = 1;
                sceIoClose(file);
            }
            log_out = out;
        }
    }
    return 0;
}

void WriterStart(void)
{
    SceUID thread = sceKernelCreateThread("mgs2tps", Writer, 0xA0, 0x1000, 0, 0, NULL);
    if (thread >= 0) {
        sceKernelStartThread(thread, 0, NULL);
    }
}

// Two quick taps in the middle of the front screen, away from the corners the game uses. Called once a frame.
#define TAP_LONG  18 // frames a tap may last
#define TAP_APART 27 // ...and the second one may be waited for
#define TAP_SLIDE 60 // touch units, 1920 across

int DoubleTap(void)
{
    static int   down, good, frames, gap, x0, y0, since = TAP_APART;
    SceTouchData touch;
    int          fingers = sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) > 0 ? (int)touch.reportNum : 0, x, y;

    if (since < TAP_APART) {
        since++;
    }
    if (fingers > 0) {
        x = touch.report[0].x;
        y = touch.report[0].y;
        if (!down) {
            down = 1;
            frames = 0;
            gap = since;
            x0 = x;
            y0 = y;
            good = x > 480 && x < 1440 && y > 220 && y < 820;
        }
        if (fingers > 1 || ++frames > TAP_LONG || x - x0 > TAP_SLIDE || x0 - x > TAP_SLIDE || y - y0 > TAP_SLIDE || y0 - y > TAP_SLIDE) {
            good = 0;
        }
        return 0;
    }
    if (!down) {
        return 0;
    }
    down = 0;
    since = good ? 0 : TAP_APART;
    if (good && gap < TAP_APART) {
        since = TAP_APART;
        return 1;
    }
    return 0;
}
