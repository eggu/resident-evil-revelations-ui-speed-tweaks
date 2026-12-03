#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdint.h>

#define THISCALL __attribute__((thiscall))
#define FIELD(type, object, offset) (*(type *)((BYTE *)(object) + (offset)))

#define DEFAULT_RENET_TIMEOUT_MS 3000u
// The title scene updates every frame on the title screen and in the main menus.
// Every change is limited to that scene; gameplay, episode endings and results stay native.
#define TITLE_SCENE_GRACE_MS 1000u

static BOOL remove_save_display_wait, remove_save_load_message_waits, auto_close_complete;
static BOOL auto_confirm_information, auto_confirm_startup, auto_confirm_renet;
static BOOL override_renet_timeout, skip_eye_sequence;
static uint32_t renet_timeout_ms = DEFAULT_RENET_TIMEOUT_MS;
static float eye_fade_seconds;
static float menu_timeline_speed, menu_fade_speed, main_menu_opening_speed;
static float title_timeline_speed, title_exit_timer_speed, title_exit_fade_speed;
static float save_load_speed, startup_notice_speed, renet_failure_speed;

static BOOL setting_enabled(const WCHAR *path, const WCHAR *section, const WCHAR *key)
{
    WCHAR value[4];
    return GetPrivateProfileStringW(section, key, L"", value, 4, path) != 1 || value[0] != L'0';
}

static BOOL read_number(const WCHAR *path, const WCHAR *section, const WCHAR *key, WCHAR value[32])
{
    DWORD length = GetPrivateProfileStringW(section, key, L"", value, 32, path);
    return length && length < 31;
}

static float decimal_setting(const WCHAR *path, const WCHAR *section, const WCHAR *key,
                             float fallback, float minimum, float maximum)
{
    WCHAR value[32];
    if (!read_number(path, section, key, value))
        return fallback;
    const WCHAR *digit = value;
    unsigned whole = 0;
    for (; *digit >= L'0' && *digit <= L'9'; ++digit) {
        whole = whole * 10 + (*digit - L'0');
        if (whole > maximum)
            return fallback;
    }
    float number = (float)whole;
    if (*digit == L'.') {
        float place = 0.1f;
        for (++digit; *digit >= L'0' && *digit <= L'9'; ++digit) {
            number += (*digit - L'0') * place;
            place *= 0.1f;
        }
    }
    return !*digit && number >= minimum && number <= maximum ? number : fallback;
}

// Speed 1 keeps the original timing and leaves that patch uninstalled.
static float animation_speed(const WCHAR *path, const WCHAR *key)
{
    return decimal_setting(path, L"AnimationSpeed", key, 4.0f, 0.25f, 16.0f);
}

static uint32_t timeout_setting(const WCHAR *path)
{
    WCHAR value[32];
    if (!read_number(path, L"RENETTimeout", L"Seconds", value))
        return DEFAULT_RENET_TIMEOUT_MS;
    uint32_t seconds = 0;
    const WCHAR *digit = value;
    for (; *digit >= L'0' && *digit <= L'9'; ++digit) {
        seconds = seconds * 10 + (*digit - L'0');
        if (seconds > UINT32_MAX / 1000)
            return DEFAULT_RENET_TIMEOUT_MS;
    }
    return seconds && !*digit ? seconds * 1000 : DEFAULT_RENET_TIMEOUT_MS;
}

static void load_settings(HINSTANCE module)
{
    const WCHAR name[] = L"RERev.UISpeedTweaks.ini";
    WCHAR path[MAX_PATH];
    DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
    if (length >= MAX_PATH)
        length = 0;
    while (length && path[length - 1] != L'\\')
        --length;
    if (!length || length + sizeof name / sizeof *name > MAX_PATH)
        path[0] = L'\0';
    else
        memcpy(path + length, name, sizeof name);

    remove_save_display_wait = setting_enabled(path, L"RemoveWaits", L"Enabled");
    remove_save_load_message_waits = remove_save_display_wait;
    auto_close_complete = setting_enabled(path, L"AutoConfirm", L"Messages");
    auto_confirm_startup = auto_close_complete;
    auto_confirm_information = auto_close_complete;
    auto_confirm_renet = setting_enabled(path, L"AutoConfirm", L"RENETFailure");
    override_renet_timeout = setting_enabled(path, L"RENETTimeout", L"Enabled");
    renet_timeout_ms = timeout_setting(path);
    skip_eye_sequence = setting_enabled(path, L"SkipTitleEyeSequence", L"Enabled");
    // ponytail: 0.5 s base keeps the measured 0.125 s fade at the default 4x.
    eye_fade_seconds = 0.5f / decimal_setting(path, L"SkipTitleEyeSequence", L"FadeSpeed", 4.0f, 0.25f, 16.0f);
    title_timeline_speed = animation_speed(path, L"Title");
    title_exit_timer_speed = title_timeline_speed;
    title_exit_fade_speed = title_timeline_speed;
    menu_timeline_speed = animation_speed(path, L"Menu");
    menu_fade_speed = menu_timeline_speed;
    main_menu_opening_speed = menu_timeline_speed;
    save_load_speed = animation_speed(path, L"Messages");
    startup_notice_speed = save_load_speed;
    renet_failure_speed = save_load_speed;
}

static volatile DWORD title_scene_tick;
static volatile LONG title_scene_seen;

// Called from the assembly stubs below, so it must not touch SSE or x87 registers.
static BOOL rerev_in_title_scene(void) __asm__("rerev_in_title_scene");
static BOOL __attribute__((used, target("general-regs-only"))) rerev_in_title_scene(void)
{
    return title_scene_seen && GetTickCount() - title_scene_tick < TITLE_SCENE_GRACE_MS;
}

// Sets ZF when the game is outside the title scene; preserves every register and xmm0-7.
#define IN_TITLE_SCENE \
    "pushal; sub $128, %esp;" \
    "movups %xmm0, (%esp); movups %xmm1, 16(%esp); movups %xmm2, 32(%esp); movups %xmm3, 48(%esp);" \
    "movups %xmm4, 64(%esp); movups %xmm5, 80(%esp); movups %xmm6, 96(%esp); movups %xmm7, 112(%esp);" \
    "call rerev_in_title_scene; testb %al, %al;" \
    "movups (%esp), %xmm0; movups 16(%esp), %xmm1; movups 32(%esp), %xmm2; movups 48(%esp), %xmm3;" \
    "movups 64(%esp), %xmm4; movups 80(%esp), %xmm5; movups 96(%esp), %xmm6; movups 112(%esp), %xmm7;" \
    "lea 128(%esp), %esp; popal;"

// Replaces "mulss xmm0, [0x108a92c]" in the saving banner: no wait in the title scene only.
static void __attribute__((naked, used)) banner_timer(void)
{
    __asm__(IN_TITLE_SCENE "jz 1f; xorps %xmm0, %xmm0; ret; 1: mulss 0x108a92c, %xmm0; ret");
}

// Replaces "mulss xmm0, [0x1097c74]" in the save flow message timers.
static void __attribute__((naked, used)) save_message_timer(void)
{
    __asm__(IN_TITLE_SCENE "jz 1f; xorps %xmm0, %xmm0; ret; 1: mulss 0x1097c74, %xmm0; ret");
}

// Replace "mov reg, [0x11e0534]; fld [reg+0x38]" in the load flow message timers.
static void __attribute__((naked, used)) load_message_timer_ecx(void)
{
    __asm__(IN_TITLE_SCENE "movl 0x11e0534, %ecx; jz 1f; fldz; ret; 1: flds 0x38(%ecx); ret");
}

static void __attribute__((naked, used)) load_message_timer_edx(void)
{
    __asm__(IN_TITLE_SCENE "movl 0x11e0534, %edx; jz 1f; fldz; ret; 1: flds 0x38(%edx); ret");
}

// Replaces "movss xmm0, [0x108c070]" (14.0) in the title exit wait.
static float title_exit_wait __asm__("rerev_title_exit_wait") __attribute__((used)) = 14.0f;
static void __attribute__((naked, used)) title_exit_timer(void)
{
    __asm__(IN_TITLE_SCENE "jz 1f; movss rerev_title_exit_wait, %xmm0; ret; 1: movss 0x108c070, %xmm0; ret");
}

static const BYTE timer_setup[] = {
    0xf3, 0x0f, 0x10, 0x40, 0x38,                 // movss xmm0,[eax+0x38]
    0xf3, 0x0f, 0x59, 0x05, 0x2c, 0xa9, 0x08, 0x01 // mulss xmm0,[0x108a92c]
};

static BOOL supported_image(void)
{
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    if (base != (BYTE *)0x00400000)
        return FALSE;

    const IMAGE_DOS_HEADER *dos = (const void *)base;
    const IMAGE_NT_HEADERS32 *pe = (const void *)(base + dos->e_lfanew);
    return pe->FileHeader.Machine == IMAGE_FILE_MACHINE_I386 &&
           pe->FileHeader.TimeDateStamp == 0x65a78e7e &&
           pe->OptionalHeader.SizeOfImage == 0x00e1a000;
}

static BOOL patch_code(uintptr_t address, const BYTE *expected, const BYTE *replacement, SIZE_T size)
{
    BYTE *site = (void *)address;
    for (SIZE_T i = 0; i < size; ++i)
        if (site[i] != expected[i])
            return FALSE;
    DWORD old, unused;
    if (!VirtualProtect(site, size, PAGE_EXECUTE_READWRITE, &old))
        return FALSE;
    memcpy(site, replacement, size);
    FlushInstructionCache(GetCurrentProcess(), site, size);
    VirtualProtect(site, size, old, &unused);
    return TRUE;
}

// Replaces an instruction with a call to a stub, padding the rest with NOPs.
static BOOL patch_call(uintptr_t site, const BYTE *expected, SIZE_T size, void (*stub)(void))
{
    BYTE replacement[16];
    if (size < 5 || size > sizeof replacement)
        return FALSE;
    memset(replacement, 0x90, size);
    replacement[0] = 0xe8;
    uint32_t displacement = (uintptr_t)stub - site - 5;
    memcpy(replacement + 1, &displacement, sizeof displacement);
    return patch_code(site, expected, replacement, size);
}

static BOOL remove_display_wait(void)
{
    // The existing state machine still waits for the close flag at object +0x274.
    return patch_call(0x822288, timer_setup + 5, 8, banner_timer);
}

static BOOL remove_save_load_waits(void)
{
    // Keep the save manager's busy checks and skip only the message timers.
    const BYTE save_timer[] = {0xf3, 0x0f, 0x59, 0x05, 0x74, 0x7c, 0x09, 0x01};
    const uintptr_t save_sites[] = {0x8b18d7, 0x8b190f, 0x8b20c3, 0x8b29e9, 0x8b3c12};
    BOOL applied = TRUE;
    for (unsigned i = 0; i < sizeof save_sites / sizeof *save_sites; ++i)
        applied &= patch_call(save_sites[i], save_timer, sizeof save_timer, save_message_timer);

    const BYTE load_timer_ecx[] = {0x8b, 0x0d, 0x34, 0x05, 0x1e, 0x01, 0xd9, 0x41, 0x38};
    const BYTE load_timer_edx[] = {0x8b, 0x15, 0x34, 0x05, 0x1e, 0x01, 0xd9, 0x42, 0x38};
    applied &= patch_call(0x8b1c53, load_timer_ecx, sizeof load_timer_ecx, load_message_timer_ecx);
    applied &= patch_call(0x8b248a, load_timer_edx, sizeof load_timer_edx, load_message_timer_edx);
    return applied;
}

static uint32_t THISCALL create_renet_request(void *steam_http, int method, const char *url)
{
    uintptr_t *methods = *(uintptr_t **)steam_http;
    uint32_t request = ((uint32_t (THISCALL *)(void *, int, const char *))methods[0])(
        steam_http, method, url);
    if (!request || method != 1 || !rerev_in_title_scene())
        return request;

    const char *path = url;
    const char *end = url;
    for (; *end && *end != '?'; ++end)
        if (*end == '/')
            path = end + 1;
    if (end - path == 9 && (!memcmp(path, "regrw.php", 9) || !memcmp(path, "regev.php", 9))) {
        // ISteamHTTP002 slot 23 sets the total deadline before SendHTTPRequest.
        if (!((BYTE (THISCALL *)(void *, uint32_t, uint32_t))methods[23])(steam_http, request, renet_timeout_ms))
            OutputDebugStringA("RERev UI Speed Tweaks: RE.NET request timeout was rejected.\r\n");
    }
    return request;
}

static BOOL install_renet_timeout(void)
{
    const uintptr_t site = 0x8a48c4;
    const BYTE original[] = {0x8b, 0x11, 0x50, 0x8b, 0x02, 0x57, 0xff, 0xd0};
    BYTE replacement[] = {0x50, 0x57, 0xe8, 0, 0, 0, 0, 0x90};
    uint32_t displacement = (uintptr_t)create_renet_request - (site + 7);
    memcpy(replacement + 3, &displacement, sizeof displacement);
    return patch_code(site, original, replacement, sizeof original);
}

static BOOL install_call(uintptr_t address, uintptr_t original, uintptr_t replacement)
{
    BYTE *site = (void *)address;
    uint32_t displacement;
    memcpy(&displacement, site + 1, sizeof displacement);
    if (*site != 0xe8 || address + 5 + displacement != original)
        return FALSE;
    DWORD old, unused;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old))
        return FALSE;
    displacement = (uint32_t)(replacement - address - 5);
    memcpy(site + 1, &displacement, sizeof displacement);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    VirtualProtect(site, 5, old, &unused);
    return TRUE;
}

// Recreate the native handler's saved ESI before entering its existing confirmed-input path.
static BYTE THISCALL __attribute__((naked, noinline)) confirm_ready_dialog(BYTE *dialog __attribute__((unused)))
{
    __asm__("push %esi; mov %ecx, %esi; push $0x7c2d20; ret");
}

static BOOL save_load_complete(unsigned file, unsigned id)
{
    return (file == 25 && (id == 0x12 || id == 0x15)) ||
           (file == 33 && id == 4);
}

static BOOL startup_autosave_notice(unsigned file, unsigned id)
{
    return file == 6 && id == 0x25;
}

static BYTE THISCALL single_ok(BYTE *dialog)
{
    if (!rerev_in_title_scene())
        return ((BYTE (THISCALL *)(BYTE *))0x7c2ca0)(dialog);
    unsigned file = FIELD(unsigned, dialog, 0x2bc);
    unsigned id = FIELD(unsigned, dialog, 0x2b8);
    if (auto_close_complete &&
        FIELD(unsigned, dialog, 0x2a8) == 0 && FIELD(unsigned, dialog, 0x2b0) == 2 &&
        save_load_complete(file, id)) {
        // The timed success notice uses this close path, which advances the state itself.
        ((void (THISCALL *)(BYTE *, unsigned))0x7c22f0)(dialog, 0);
        return 0;
    }

    // Save-related dialogs share this class. Only the known informational messages qualify.
    BOOL informational = (auto_confirm_startup && startup_autosave_notice(file, id)) ||
        (auto_confirm_information && ((file == 6 && id == 0x20) ||
            (file == 25 && (id == 0x89 || id == 0x8e)) || (file == 9 && id == 0xf0)));
    if (FIELD(unsigned, dialog, 0x2a8) == 0 && FIELD(unsigned, dialog, 0x2b0) == 2 &&
        !FIELD(BYTE, dialog, 0x2ad) && informational)
        return confirm_ready_dialog(dialog);
    return ((BYTE (THISCALL *)(BYTE *))0x7c2ca0)(dialog);
}

static BOOL renet_failure(BYTE *dialog)
{
    return FIELD(unsigned, dialog, 0x2bc) == 33 && FIELD(unsigned, dialog, 0x2b8) == 0x13;
}

// Keep the animation checks in the type-1 handler before bypassing its input test.
static void __attribute__((naked, used)) renet_failure_input(void)
{
    __asm__("jne 1f;"
            "cmpl $1, 0x2a8(%esi); jne 2f;"
            "cmpl $2, 0x2b0(%esi); jne 2f;"
            "cmpl $33, 0x2bc(%esi); jne 2f;"
            "cmpl $0x13, 0x2b8(%esi); jne 2f;"
            IN_TITLE_SCENE "jz 2f;"
            "1: push $0x7c477f; ret;"
            "2: push $0x7c481e; ret");
}

// The title autosave notice uses the type-1 handler despite having one OK.
static void __attribute__((naked, used)) title_notice_input(void)
{
    __asm__("je 1f;"
            "cmpl $1, 0x2a8(%esi); jne 2f;"
            "cmpl $2, 0x2b0(%esi); jne 2f;"
            "cmpl $6, 0x2bc(%esi); jne 2f;"
            "cmpl $0x25, 0x2b8(%esi); jne 2f;"
            IN_TITLE_SCENE "jz 2f;"
            "1: push $0x7c2ea9; ret;"
            "2: push $0x7c2f48; ret");
}

static BOOL install_input_branch(uintptr_t site, const BYTE original[6], uintptr_t handler)
{
    BYTE replacement[] = {0xe9, 0, 0, 0, 0, 0x90};
    uint32_t displacement = handler - site - 5;
    memcpy(replacement + 1, &displacement, sizeof displacement);
    return patch_code(site, original, replacement, sizeof replacement);
}

static float timeline_speed(BYTE *screen)
{
    switch (FIELD(uintptr_t, screen, 0)) {
    case 0x1082c60: { // Save/load and startup cut-ins
        unsigned file = FIELD(unsigned, screen, 0x2bc);
        unsigned id = FIELD(unsigned, screen, 0x2b8);
        if (startup_autosave_notice(file, id))
            return startup_notice_speed;
        return save_load_complete(file, id) ? save_load_speed : 1.0f;
    }
    case 0x1082d88: // RE.NET cut-in
        return renet_failure(screen) ? renet_failure_speed : 1.0f;
    case 0x108bd78: { // Main menu information and opening graphics
        BYTE *title_scene = FIELD(BYTE *, screen, 0xc90);
        return title_scene && FIELD(unsigned, title_scene, 0x30) == 0x1e
            ? main_menu_opening_speed : 1.0f;
    }
    case 0x108a934: // Out-of-game saving banner
        return save_load_speed;
    case 0x108c080: // Title
    case 0x108c1a8: // Title start
    case 0x108bf68: // Title advance background
        return title_timeline_speed;
    case 0x108ba68: // General menu
    case 0x1084ac0: // Stage select
    case 0x10846b0: // Character select
    case 0x1084978: // Session list
    case 0x1089340: // Options top
    case 0x1088b70: // Options
    case 0x10896c0: // Pause
    case 0x108a788: // Save slot list
        return menu_timeline_speed;
    default:
        return 1.0f;
    }
}

static void THISCALL menu_timeline(BYTE *screen)
{
    const float speed = rerev_in_title_scene() ? timeline_speed(screen) : 1.0f;
    if (speed == 1.0f) {
        ((void (THISCALL *)(BYTE *))0xba0700)(screen);
        return;
    }
    BYTE *system = *(BYTE **)0x11e0534;
    float delta = FIELD(float, screen, 0x10c) * FIELD(float, screen, 0x1c) / FIELD(float, system, 0x38);
    ((void (THISCALL *)(BYTE *, float))0xb9f750)(screen, delta * speed);
}

static void THISCALL menu_fade(BYTE *fade, float delta)
{
    if (rerev_in_title_scene())
        delta *= menu_fade_speed;
    ((void (THISCALL *)(BYTE *, float))0x7c1dc0)(fade, delta);
}

static void THISCALL startup_notice_fade(BYTE *fade, float delta)
{
    BYTE *dialog = fade - 0x288;
    if (rerev_in_title_scene() &&
        startup_autosave_notice(FIELD(unsigned, dialog, 0x2bc), FIELD(unsigned, dialog, 0x2b8)))
        delta *= startup_notice_speed;
    ((void (THISCALL *)(BYTE *, float))0x7c1dc0)(fade, delta);
}

static void THISCALL title_fade_out(BYTE *fade, float duration, unsigned channel)
{
    if (rerev_in_title_scene())
        duration /= title_exit_fade_speed;
    ((void (THISCALL *)(BYTE *, float, unsigned))0x8cabb0)(fade, duration, channel);
}

static BYTE THISCALL update_title_scene(BYTE *scene)
{
    static BOOL eye_faded;
    title_scene_tick = GetTickCount();
    title_scene_seen = TRUE;
    if (!skip_eye_sequence || FIELD(unsigned, scene, 0x30) != 12) {
        eye_faded = FALSE;
    } else {
        BYTE *timeline = FIELD(BYTE *, scene, 0x90);
        BYTE *fade = *(BYTE **)0x1169124;
        BYTE *fade_layer = fade ? FIELD(BYTE *, fade, 0x24) : NULL;
        if (timeline && fade_layer && !FIELD(BYTE, timeline, 0x40)) {
            float *frame = &FIELD(float, timeline, 0x34);
            if (*frame >= 35.0f && *frame < 119.0f) {
                if (!eye_faded) {
                    ((void (THISCALL *)(BYTE *, float, unsigned))0x8cab50)(fade, eye_fade_seconds, 2);
                    eye_faded = TRUE;
                } else if (FIELD(unsigned, fade_layer, 0x80) == 0xff000000u) {
                    // Resume before the next scripted event at frame 120.
                    *frame = 119.0f;
                }
            }
        }
    }
    return ((BYTE (THISCALL *)(BYTE *))0x83cc60)(scene);
}

static void log_line(HANDLE log, const char *status)
{
    DWORD written;
    OutputDebugStringA(status);
    if (log != INVALID_HANDLE_VALUE)
        WriteFile(log, status, (DWORD)lstrlenA(status), &written, NULL);
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;

    HANDLE log = CreateFileW(L"RERev.UISpeedTweaks.log", GENERIC_WRITE, FILE_SHARE_READ,
                             NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (!supported_image()) {
        log_line(log, "Unsupported executable.\r\n");
    } else {
        load_settings(module);
        // Every other change checks this hook, so it is installed first and always.
        log_line(log, install_call(0x84152b, 0x83cc60, (uintptr_t)update_title_scene)
            ? "Title scene hook enabled; changes apply only on the title screen and main menus.\r\n"
            : "Title scene patch conflict; all changes stay inactive.\r\n");
        if (remove_save_display_wait)
            log_line(log, remove_display_wait()
                ? "Save display wait disabled.\r\n" : "Save display timer patch conflict.\r\n");
        if (remove_save_load_message_waits)
            log_line(log, remove_save_load_waits()
                ? "Save and load message waits disabled.\r\n" : "Save or load message timer patch conflict.\r\n");
        if (override_renet_timeout)
            log_line(log, install_renet_timeout()
                ? "RE.NET timeout override enabled.\r\n" : "RE.NET timeout patch conflict.\r\n");
        if (auto_close_complete || auto_confirm_information || auto_confirm_startup)
            log_line(log, install_call(0x7c376e, 0x7c2ca0, (uintptr_t)single_ok)
                ? "Single OK hook enabled.\r\n" : "Single OK patch conflict.\r\n");
        if (auto_confirm_startup) {
            const BYTE title_input[] = {0x0f, 0x85, 0x9f, 0, 0, 0};
            log_line(log, install_input_branch(0x7c2ea3, title_input, (uintptr_t)title_notice_input)
                ? "Startup autosave notice auto-confirm enabled.\r\n" : "Startup notice patch conflict.\r\n");
        }
        if (startup_notice_speed != 1.0f)
            log_line(log, install_call(0x7c35eb, 0x7c1dc0, (uintptr_t)startup_notice_fade)
                ? "Startup autosave notice fade speed override enabled.\r\n" : "Startup notice fade patch conflict.\r\n");
        if (auto_confirm_renet) {
            const BYTE renet_input[] = {0x0f, 0x84, 0x9f, 0, 0, 0};
            log_line(log, install_input_branch(0x7c4779, renet_input, (uintptr_t)renet_failure_input)
                ? "RE.NET failure auto-confirm enabled.\r\n" : "RE.NET confirm patch conflict.\r\n");
        }
        if (title_exit_timer_speed != 1.0f) {
            const BYTE title_wait[] = {0xf3, 0x0f, 0x10, 0x05, 0x70, 0xc0, 0x08, 0x01};
            title_exit_wait = 14.0f / title_exit_timer_speed;
            log_line(log, *(const float *)0x108c070 == 14.0f &&
                          patch_call(0x835785, title_wait, sizeof title_wait, title_exit_timer)
                ? "Title exit timer speed override enabled.\r\n" : "Title exit timer patch conflict.\r\n");
        }
        if (title_exit_fade_speed != 1.0f)
            log_line(log, install_call(0x83d06f, 0x8cabb0, (uintptr_t)title_fade_out)
                ? "Title scene fade-out speed override enabled.\r\n" : "Title scene fade-out patch conflict.\r\n");
        if (skip_eye_sequence)
            log_line(log, "Title eye sequence shortened.\r\n");
        if (menu_timeline_speed != 1.0f || title_timeline_speed != 1.0f || main_menu_opening_speed != 1.0f ||
            save_load_speed != 1.0f || startup_notice_speed != 1.0f || renet_failure_speed != 1.0f)
            log_line(log, install_call(0x847453, 0xba0700, (uintptr_t)menu_timeline)
                ? "UI timeline speed hook enabled.\r\n" : "UI timeline patch conflict.\r\n");
        if (menu_fade_speed != 1.0f) {
            const uintptr_t fade_calls[] = {0x80097d, 0x80b00b, 0x80e3c2, 0x82fde0};
            BOOL applied = TRUE;
            for (unsigned i = 0; i < sizeof fade_calls / sizeof *fade_calls; ++i)
                applied &= install_call(fade_calls[i], 0x7c1dc0, (uintptr_t)menu_fade);
            log_line(log, applied ? "Menu fade speed override enabled.\r\n" : "Menu fade patch conflict.\r\n");
        }
    }
    if (log != INVALID_HANDLE_VALUE)
        CloseHandle(log);
    return TRUE;
}
