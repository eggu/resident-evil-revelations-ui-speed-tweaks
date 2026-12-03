#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdint.h>

#define THISCALL __attribute__((thiscall))
#define FIELD(type, object, offset) (*(type *)((BYTE *)(object) + (offset)))

#define DEFAULT_RENET_TIMEOUT_MS 3000u

static float save_load_wait_scale = 1.0f; // 1 / [ShortenWaits] SaveLoad
static BOOL auto_confirm_information, auto_confirm_startup, auto_confirm_renet;
static BOOL override_renet_timeout, skip_eye_sequence, skip_episode_recap;
static uint32_t renet_timeout_ms = DEFAULT_RENET_TIMEOUT_MS;
static float eye_fade_seconds;
static float menu_timeline_speed, menu_fade_speed, main_menu_opening_speed;
static float title_timeline_speed, title_exit_timer_speed, title_exit_fade_speed;
static float message_speed, raid_result_speed;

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

    save_load_wait_scale = 1.0f / decimal_setting(path, L"ShortenWaits", L"SaveLoad", 10.0f, 1.0f, 100.0f);
    auto_confirm_information = setting_enabled(path, L"AutoConfirm", L"Messages");
    auto_confirm_startup = auto_confirm_information;
    auto_confirm_renet = setting_enabled(path, L"AutoConfirm", L"RENETFailure");
    override_renet_timeout = setting_enabled(path, L"RENETTimeout", L"Enabled");
    renet_timeout_ms = timeout_setting(path);
    skip_eye_sequence = setting_enabled(path, L"SkipTitleEyeSequence", L"Enabled");
    skip_episode_recap = setting_enabled(path, L"SkipEpisodeRecap", L"Enabled");
    // ponytail: 0.5 s base keeps the measured 0.125 s fade at the default 4x.
    eye_fade_seconds = 0.5f / decimal_setting(path, L"SkipTitleEyeSequence", L"FadeSpeed", 4.0f, 0.25f, 16.0f);
    title_timeline_speed = animation_speed(path, L"Title");
    title_exit_timer_speed = title_timeline_speed;
    title_exit_fade_speed = title_timeline_speed;
    menu_timeline_speed = animation_speed(path, L"Menu");
    menu_fade_speed = menu_timeline_speed;
    main_menu_opening_speed = menu_timeline_speed;
    message_speed = animation_speed(path, L"Messages");
    raid_result_speed = decimal_setting(path, L"AnimationSpeed", L"RaidResult", 3.0f, 0.25f, 16.0f);
}

// Results stayed undrawn behind the episode ending in builds with every change active, while a
// build without in-game changes continued normally. While uGUI_EpisodeEnding updates (and for a
// short time after it), the game runs unchanged; the save/load waits stay shorter.
#define EPISODE_ENDING_GRACE_MS 2000u
static volatile DWORD episode_ending_tick;
static volatile LONG episode_ending_seen;

// Called from the assembly stubs below, so it must not touch SSE or x87 registers.
static BOOL rerev_changes_allowed(void) __asm__("rerev_changes_allowed");
static BOOL __attribute__((used, target("general-regs-only"))) rerev_changes_allowed(void)
{
    return !episode_ending_seen || GetTickCount() - episode_ending_tick >= EPISODE_ENDING_GRACE_MS;
}

// After some episodes (5 and 7 so far), uGUI_EpisodeEnding, the uGUISubtitles that share its
// GUI resource stay drawn over the running results screen; the task that
// owns the ending only ever calls uGUI_EpisodeTitle's close function. Once the results screen
// runs, hide them the way the game hides its own screens (clearing +0xc bits 0xc00).
#define UNIT_DRAWN 0xc00u
static volatile DWORD result_screen_tick;
static volatile LONG result_screen_seen;

static void THISCALL update_result_screen(BYTE *screen)
{
    if ((FIELD(unsigned, screen, 0x148) & 1) && FIELD(void *, screen, 0xf0) && FIELD(unsigned, screen, 0x3cc)) {
        result_screen_tick = GetTickCount();
        result_screen_seen = TRUE;
    }
    ((void (THISCALL *)(BYTE *))0x81bae0)(screen);
}

static void hide_episode_ending(BYTE *ending)
{
    void *resource = FIELD(void *, ending, 0xf0);
    FIELD(unsigned, ending, 0xc) &= ~UNIT_DRAWN;
    FIELD(unsigned, ending, 0x148) &= ~1u;
    BYTE *units = *(BYTE **)0x11e0184;
    unsigned groups = units ? FIELD(unsigned, units, 0x620) : 0;
    for (unsigned i = 0; i < groups && i < 64; ++i)
        for (BYTE *unit = FIELD(BYTE *, units, 0x2c + i * 0x18); unit; unit = FIELD(BYTE *, unit, 0x14)) {
            uintptr_t vtable = FIELD(uintptr_t, unit, 0);
            // uGUISubtitles drawing the ending's title text from the same resource
            if (vtable == 0x10d0348 && resource && FIELD(void *, unit, 0xf0) == resource) {
                FIELD(unsigned, unit, 0xc) &= ~UNIT_DRAWN;
                FIELD(unsigned, unit, 0x148) &= ~1u;
            }
        }
}

static void THISCALL update_episode_ending(BYTE *screen)
{
    episode_ending_tick = GetTickCount();
    episode_ending_seen = TRUE;
    ((void (THISCALL *)(BYTE *))0x79d760)(screen);
    if (result_screen_seen && GetTickCount() - result_screen_tick < 1000u &&
        (FIELD(unsigned, screen, 0xc) & UNIT_DRAWN))
        hide_episode_ending(screen);
}

// Sets ZF while the episode ending runs; preserves every register and xmm0-7.
#define CHANGES_ALLOWED \
    "pushal; sub $128, %esp;" \
    "movups %xmm0, (%esp); movups %xmm1, 16(%esp); movups %xmm2, 32(%esp); movups %xmm3, 48(%esp);" \
    "movups %xmm4, 64(%esp); movups %xmm5, 80(%esp); movups %xmm6, 96(%esp); movups %xmm7, 112(%esp);" \
    "call rerev_changes_allowed; testb %al, %al;" \
    "movups (%esp), %xmm0; movups 16(%esp), %xmm1; movups 32(%esp), %xmm2; movups 48(%esp), %xmm3;" \
    "movups 64(%esp), %xmm4; movups 80(%esp), %xmm5; movups 96(%esp), %xmm6; movups 112(%esp), %xmm7;" \
    "lea 128(%esp), %esp; popal;"

static float wait_scale __asm__("rerev_wait_scale") __attribute__((used)) = 1.0f;

// The game still opens and closes each message in its own order; only the fixed waits are shorter.
// Replaces "mulss xmm0, [0x108a92c]" in the saving banner.
static void __attribute__((naked, used)) banner_timer(void)
{
    __asm__("mulss 0x108a92c, %xmm0; mulss rerev_wait_scale, %xmm0; ret");
}

// Replaces "mulss xmm0, [0x1097c74]" in the save flow message timers.
static void __attribute__((naked, used)) save_message_timer(void)
{
    __asm__("mulss 0x1097c74, %xmm0; mulss rerev_wait_scale, %xmm0; ret");
}

// Replace "mov reg, [0x11e0534]; fld [reg+0x38]" (one second) in the save and load message timers.
static void __attribute__((naked, used)) load_message_timer_ecx(void)
{
    __asm__("movl 0x11e0534, %ecx; flds 0x38(%ecx); fmuls rerev_wait_scale; ret");
}

static void __attribute__((naked, used)) load_message_timer_edx(void)
{
    __asm__("movl 0x11e0534, %edx; flds 0x38(%edx); fmuls rerev_wait_scale; ret");
}

// Replaces "movss xmm0, [0x108c070]" (14.0) in the title exit wait.
static float title_exit_wait __asm__("rerev_title_exit_wait") __attribute__((used)) = 14.0f;
static void __attribute__((naked, used)) title_exit_timer(void)
{
    __asm__(CHANGES_ALLOWED "jz 1f; movss rerev_title_exit_wait, %xmm0; ret; 1: movss 0x108c070, %xmm0; ret");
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

static BOOL shorten_banner_wait(void)
{
    // The existing state machine still waits for the close flag at object +0x274.
    return patch_call(0x822288, timer_setup + 5, 8, banner_timer);
}

static BOOL shorten_save_load_waits(void)
{
    // Keep the save manager's busy checks and shorten only the message timers.
    const BYTE save_timer[] = {0xf3, 0x0f, 0x59, 0x05, 0x74, 0x7c, 0x09, 0x01};
    const uintptr_t save_sites[] = {0x8b18d7, 0x8b190f, 0x8b20c3, 0x8b29e9, 0x8b3c12};
    BOOL applied = TRUE;
    for (unsigned i = 0; i < sizeof save_sites / sizeof *save_sites; ++i)
        applied &= patch_call(save_sites[i], save_timer, sizeof save_timer, save_message_timer);

    const BYTE load_timer_ecx[] = {0x8b, 0x0d, 0x34, 0x05, 0x1e, 0x01, 0xd9, 0x41, 0x38};
    const BYTE load_timer_edx[] = {0x8b, 0x15, 0x34, 0x05, 0x1e, 0x01, 0xd9, 0x42, 0x38};
    applied &= patch_call(0x8b1c53, load_timer_ecx, sizeof load_timer_ecx, load_message_timer_ecx);
    applied &= patch_call(0x8b248a, load_timer_edx, sizeof load_timer_edx, load_message_timer_edx);
    // How long "Save successful." stays before the save flow closes it.
    applied &= patch_call(0x8b30b6, load_timer_ecx, sizeof load_timer_ecx, load_message_timer_ecx);
    return applied;
}

static uint32_t THISCALL create_renet_request(void *steam_http, int method, const char *url)
{
    uintptr_t *methods = *(uintptr_t **)steam_http;
    uint32_t request = ((uint32_t (THISCALL *)(void *, int, const char *))methods[0])(
        steam_http, method, url);
    if (!request || method != 1 || !rerev_changes_allowed())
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

static BOOL startup_autosave_notice(unsigned file, unsigned id)
{
    return file == 6 && id == 0x25;
}

static BYTE THISCALL single_ok(BYTE *dialog)
{
    if (!rerev_changes_allowed())
        return ((BYTE (THISCALL *)(BYTE *))0x7c2ca0)(dialog);
    unsigned file = FIELD(unsigned, dialog, 0x2bc);
    unsigned id = FIELD(unsigned, dialog, 0x2b8);
    // Save-related dialogs share this class. Only the known informational messages qualify.
    BOOL informational = (auto_confirm_startup && startup_autosave_notice(file, id)) ||
        (auto_confirm_information && ((file == 6 && id == 0x20) ||
            (file == 25 && (id == 0x89 || id == 0x8e)) || (file == 9 && id == 0xf0)));
    if (FIELD(unsigned, dialog, 0x2a8) == 0 && FIELD(unsigned, dialog, 0x2b0) == 2 &&
        !FIELD(BYTE, dialog, 0x2ad) && informational)
        return confirm_ready_dialog(dialog);
    return ((BYTE (THISCALL *)(BYTE *))0x7c2ca0)(dialog);
}

// Keep the animation checks in the type-1 handler before bypassing its input test.
static void __attribute__((naked, used)) renet_failure_input(void)
{
    __asm__("jne 1f;"
            "cmpl $1, 0x2a8(%esi); jne 2f;"
            "cmpl $2, 0x2b0(%esi); jne 2f;"
            "cmpl $33, 0x2bc(%esi); jne 2f;"
            "cmpl $0x13, 0x2b8(%esi); jne 2f;"
            CHANGES_ALLOWED "jz 2f;"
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
            CHANGES_ALLOWED "jz 2f;"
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

// Game mode at [[0x1169108]+0x24]+0x20: 0 = campaign, 1 = Raid (the results screen reads Raid scores then).
static BOOL raid_mode(void)
{
    BYTE *game = *(BYTE **)0x1169108;
    BYTE *mode = game ? FIELD(BYTE *, game, 0x24) : NULL;
    return mode && FIELD(unsigned, mode, 0x20) == 1;
}

// Raid results run as uGUI_Result state 4, whose steps wait on timers fed by the screen's frame
// delta at +0x1c (about one second per step). Scale that delta while the step runs.
static void THISCALL raid_result_step(BYTE *screen)
{
    if (!raid_mode() || !rerev_changes_allowed()) {
        ((void (THISCALL *)(BYTE *))0x81d850)(screen);
        return;
    }
    const float delta = FIELD(float, screen, 0x1c);
    FIELD(float, screen, 0x1c) = delta * raid_result_speed;
    ((void (THISCALL *)(BYTE *))0x81d850)(screen);
    FIELD(float, screen, 0x1c) = delta;
}

static float timeline_speed(BYTE *screen)
{
    switch (FIELD(uintptr_t, screen, 0)) {
    case 0x1082c60: // uGUI_CutInRevel: confirmations (quit, save) and notices
    case 0x1082d88: // uGUI_CutInReNet
        return message_speed;
    case 0x108bd78: { // Main menu information and opening graphics
        BYTE *title_scene = FIELD(BYTE *, screen, 0xc90);
        return title_scene && FIELD(unsigned, title_scene, 0x30) == 0x1e
            ? main_menu_opening_speed : 1.0f;
    }
    case 0x108a390: // uGUI_Result
    case 0x108a060: // uGUI_CutInReward
        return raid_mode() ? raid_result_speed : 1.0f;
    case 0x108a934: // Out-of-game saving banner
        return message_speed;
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
    const float speed = rerev_changes_allowed() ? timeline_speed(screen) : 1.0f;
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
    if (rerev_changes_allowed())
        delta *= menu_fade_speed;
    ((void (THISCALL *)(BYTE *, float))0x7c1dc0)(fade, delta);
}

static void THISCALL message_fade(BYTE *fade, float delta)
{
    if (rerev_changes_allowed())
        delta *= message_speed;
    ((void (THISCALL *)(BYTE *, float))0x7c1dc0)(fade, delta);
}

static void THISCALL title_fade_out(BYTE *fade, float duration, unsigned channel)
{
    if (rerev_changes_allowed())
        duration /= title_exit_fade_speed;
    ((void (THISCALL *)(BYTE *, float, unsigned))0x8cabb0)(fade, duration, channel);
}

static BYTE THISCALL update_title_scene(BYTE *scene)
{
    static BOOL eye_faded;
    if (FIELD(unsigned, scene, 0x30) != 12) {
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

// Cutscene movies play from demo\d3\<name>\<name>.wmv. Episodes 2 to 12 open with a
// "Previously on" recap named <episode>1_010_0, with the episode written as 2-9, a, b or c.
static char current_movie[16];

static BOOL episode_recap(const char *name)
{
    return ((name[0] >= '2' && name[0] <= '9') || (name[0] >= 'a' && name[0] <= 'c')) &&
           !strcmp(name + 1, "1_010_0");
}

static uint32_t THISCALL play_movie(void *player, const char *name, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    lstrcpynA(current_movie, name ? name : "", sizeof current_movie);
    return ((uint32_t (THISCALL *)(void *, const char *, uint32_t, uint32_t, uint32_t, uint32_t))0x785580)(
        player, name, a, b, c, d);
}

// While a movie plays (player state 5), the player first asks whether the movie has stopped,
// then checks the skip input. Answering "stopped" for the recap takes the native skip path:
// the second check still sees the movie running, so the player treats it as skipped and stops it.
static BYTE THISCALL movie_stopped(void *movie)
{
    if (episode_recap(current_movie))
        return 1;
    return ((BYTE (THISCALL *)(void *))0x8741f0)(movie);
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
        // Every change other than the save/load waits checks this hook.
        const uintptr_t episode_ending_update = 0x79d760;
        const uintptr_t hooked_update = (uintptr_t)update_episode_ending;
        log_line(log, patch_code(0x107f750, (const BYTE *)&episode_ending_update,
                                 (const BYTE *)&hooked_update, sizeof hooked_update)
            ? "Episode ending guard enabled; the game runs unchanged during episode endings.\r\n"
            : "Episode ending guard conflict; in-game changes stay as they are.\r\n");
        const uintptr_t result_update = 0x81bae0;
        const uintptr_t hooked_result_update = (uintptr_t)update_result_screen;
        log_line(log, patch_code(0x108a3b0, (const BYTE *)&result_update,
                                 (const BYTE *)&hooked_result_update, sizeof hooked_result_update)
            ? "Results screen overlay fix enabled.\r\n" : "Results screen overlay fix conflict.\r\n");
        if (save_load_wait_scale != 1.0f) {
            // The game still closes save and load messages itself, only sooner.
            wait_scale = save_load_wait_scale;
            log_line(log, shorten_banner_wait() && shorten_save_load_waits()
                ? "Save and load waits shortened.\r\n" : "Save or load wait patch conflict.\r\n");
        }
        if (override_renet_timeout)
            log_line(log, install_renet_timeout()
                ? "RE.NET timeout override enabled.\r\n" : "RE.NET timeout patch conflict.\r\n");
        if (auto_confirm_information || auto_confirm_startup)
            log_line(log, install_call(0x7c376e, 0x7c2ca0, (uintptr_t)single_ok)
                ? "Single OK hook enabled.\r\n" : "Single OK patch conflict.\r\n");
        if (auto_confirm_startup) {
            const BYTE title_input[] = {0x0f, 0x85, 0x9f, 0, 0, 0};
            log_line(log, install_input_branch(0x7c2ea3, title_input, (uintptr_t)title_notice_input)
                ? "Startup autosave notice auto-confirm enabled.\r\n" : "Startup notice patch conflict.\r\n");
        }
        if (message_speed != 1.0f)
            // Fades of uGUI_CutInRevel and uGUI_CutInReNet message windows.
            log_line(log, install_call(0x7c35eb, 0x7c1dc0, (uintptr_t)message_fade) &&
                          install_call(0x7c4e6b, 0x7c1dc0, (uintptr_t)message_fade)
                ? "Message window fade speed override enabled.\r\n" : "Message window fade patch conflict.\r\n");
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
        if (raid_result_speed != 1.0f) {
            const uintptr_t raid_step = 0x81d850;
            const uintptr_t hooked_raid_step = (uintptr_t)raid_result_step;
            log_line(log, patch_code(0x108a2a8, (const BYTE *)&raid_step, (const BYTE *)&hooked_raid_step,
                                     sizeof hooked_raid_step)
                ? "Raid results speed override enabled.\r\n" : "Raid results patch conflict.\r\n");
        }
        if (skip_episode_recap) {
            const uintptr_t play_calls[] = {0x430020, 0x439eb4, 0x43baf3, 0x74d0cb, 0x785c04};
            const uintptr_t stopped_calls[] = {0x78604a, 0x78613a};
            BOOL applied = TRUE;
            for (unsigned i = 0; i < sizeof play_calls / sizeof *play_calls; ++i)
                applied &= install_call(play_calls[i], 0x785580, (uintptr_t)play_movie);
            for (unsigned i = 0; i < sizeof stopped_calls / sizeof *stopped_calls; ++i)
                applied &= install_call(stopped_calls[i], 0x8741f0, (uintptr_t)movie_stopped);
            log_line(log, applied ? "Episode recap skip enabled.\r\n" : "Episode recap patch conflict.\r\n");
        }
        if (skip_eye_sequence)
            log_line(log, install_call(0x84152b, 0x83cc60, (uintptr_t)update_title_scene)
                ? "Title eye sequence shortened.\r\n" : "Title eye sequence patch conflict.\r\n");
        if (menu_timeline_speed != 1.0f || title_timeline_speed != 1.0f || main_menu_opening_speed != 1.0f ||
            message_speed != 1.0f || raid_result_speed != 1.0f)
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
