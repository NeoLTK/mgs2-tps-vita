// mgs2tps: a third-person camera for Metal Gear Solid 2, PS Vita HD Collection (PCSE00020). taiHEN user plugin.
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <taihen.h>
#include "game.h"
#include "plugin.h"

unsigned game_text, game_data;

// the first bytes of what is hooked or called: another version of the game is left alone
static const struct {
    unsigned      address;
    unsigned char code[14];
} known[] = {
    { F_CAMERAS_ACT, { 0x2D, 0xE9, 0xF0, 0x4F, 0x2D, 0xED, 0x10, 0x8A, 0x9D, 0xB0, 0xEB, 0x46, 0x0B, 0xF1 } },
    { F_USE_STICK_R, { 0xD0, 0xF8, 0xCC, 0x0A, 0xB0, 0xF9, 0x0A, 0x00, 0x10, 0xF0, 0x02, 0x00, 0x70, 0x47 } },
    { F_INTO_EYES, { 0x2D, 0xE9, 0x30, 0x41, 0x47, 0xF2, 0x70, 0x01, 0xC8, 0xF2, 0x24, 0x21, 0x09, 0x68 } },
    { F_LINE_CHECK, { 0x2D, 0xE9, 0xF0, 0x47, 0x84, 0xB0, 0x0C, 0x9E, 0x81, 0x46, 0x46, 0xF2, 0xF0, 0x7A } },
    { F_LINE_HIT, { 0x46, 0xF2, 0xF0, 0x71, 0xC8, 0xF2, 0xB4, 0x11, 0x11, 0xF5, 0xA6, 0x62, 0x12, 0xF5 } },
    { F_RATE_CHOICE, { 0x2D, 0xE9, 0xF0, 0x41, 0x49, 0xF2, 0x0C, 0x00, 0xC8, 0xF2, 0x8D, 0x10, 0x00, 0x68 } },
    { F_AREA_NAME, { 0x42, 0xF2, 0x88, 0x50, 0xC8, 0xF2, 0x81, 0x20, 0x01, 0x68, 0x47, 0xF6, 0xBC, 0x50 } },
    { F_BLEND_EASE, { 0x70, 0xB5, 0x14, 0x1C, 0x0D, 0x1C, 0x06, 0x1C, 0x15, 0xF1, 0xD0, 0x00, 0x14, 0xF1 } },
};

// the next hook of the function, or the game's: TAI_CONTINUE with the arguments' types (it has none in C23)
#define NEXT(hook, ref, ...)                                                                    \
    ({                                                                                          \
        struct _tai_hook_user* cur_ = (struct _tai_hook_user*)(ref);                            \
        struct _tai_hook_user* next_ = (struct _tai_hook_user*)cur_->next;                      \
        ((__typeof__(hook)*)(next_ ? next_->func : cur_->old))(__VA_ARGS__);                    \
    })

static tai_hook_ref_t cameras_ref, stick_ref, eyes_ref, rate_ref;
static SceUID         cameras_hook = -1, stick_hook = -1, eyes_hook = -1, rate_hook = -1;

static void CamerasAct(void* cameras)
{
    if (!cameras_ref) {
        return; // being hooked
    }
    Rate(cameras);
    TpsBefore(cameras);
    NEXT(CamerasAct, cameras_ref, cameras);
    TpsAfter(cameras);
}

static int UseStickR(void* work)
{
    return stick_ref ? TpsStickR(work, NEXT(UseStickR, stick_ref, work)) : 0;
}

// Into the eyes of a man in a locker, at a terminal, coming up from the water: his body stays as the game has put it. Turned to
// where the view looked, he would not face the slits of the locker, and would come out of it through the wall.
static void IntoEyes(void* work)
{
    int inherit = VAR(int, V_INHERIT_ROT);
    if (eyes_ref) {
        VAR(int, V_INHERIT_ROT) = 0;
        NEXT(IntoEyes, eyes_ref, work);
        VAR(int, V_INHERIT_ROT) = inherit;
    }
}

static void RateChoice(void)
{
    if (rate_ref && !RateChoose()) {
        NEXT(RateChoice, rate_ref);
    }
}

int module_stop(SceSize size, const void* args)
{
    (void)size;
    (void)args;
    if (rate_hook >= 0) {
        taiHookRelease(rate_hook, rate_ref);
    }
    if (eyes_hook >= 0) {
        taiHookRelease(eyes_hook, eyes_ref);
    }
    if (stick_hook >= 0) {
        taiHookRelease(stick_hook, stick_ref);
    }
    if (cameras_hook >= 0) {
        taiHookRelease(cameras_hook, cameras_ref);
    }
    return SCE_KERNEL_STOP_SUCCESS;
}

int _start(SceSize size, const void* args) __attribute__((weak, alias("module_start")));
int module_start(SceSize size, const void* args)
{
    tai_module_info_t   tai = { .size = sizeof(tai) };
    SceKernelModuleInfo module = { .size = sizeof(module) };
    unsigned            i;

    (void)size;
    (void)args;
    if (taiGetModuleInfo(TAI_MAIN_MODULE, &tai) < 0 || sceKernelGetModuleInfo(tai.modid, &module) < 0 ||
        module.segments[0].memsz != GAME_TEXT_SIZE) {
        return SCE_KERNEL_START_SUCCESS; // the collection's menu, or MGS 3
    }
    game_text = (unsigned)module.segments[0].vaddr;
    game_data = (unsigned)module.segments[1].vaddr;
    SettingsRead();
    if (settings.view == 0 && !settings.double_tap && !settings.fps60) {
        Log("mgs2tps: view, double_tap and fps60 are 0, nothing done\n");
        WriterStart();
        return SCE_KERNEL_START_SUCCESS;
    }
    for (i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        if (sceClibMemcmp((const void*)GT(known[i].address), known[i].code, sizeof(known[i].code)) != 0) {
            Log("mgs2tps: not the version of the game it knows (%08x), nothing done\n", known[i].address);
            WriterStart();
            return SCE_KERNEL_START_SUCCESS;
        }
    }
    cameras_hook = taiHookFunctionOffset(&cameras_ref, tai.modid, 0, F_CAMERAS_ACT - GAME_TEXT, 1, CamerasAct);
    stick_hook = taiHookFunctionOffset(&stick_ref, tai.modid, 0, F_USE_STICK_R - GAME_TEXT, 1, UseStickR);
    eyes_hook = taiHookFunctionOffset(&eyes_ref, tai.modid, 0, F_INTO_EYES - GAME_TEXT, 1, IntoEyes);
    if (settings.fps60) {
        rate_hook = taiHookFunctionOffset(&rate_ref, tai.modid, 0, F_RATE_CHOICE - GAME_TEXT, 1, RateChoice);
    }
    WriterStart();
    Log("mgs2tps 0.2.1: game at %08x and %08x, hooks %08x %08x %08x %08x, view %d\n", game_text, game_data, (unsigned)cameras_hook,
        (unsigned)stick_hook, (unsigned)eyes_hook, (unsigned)rate_hook, settings.view);
    return SCE_KERNEL_START_SUCCESS;
}
