/* The first gamepad that is connected. Its buttons are keys, such as "pad_a", and its sticks go from -1 to 1. It can be
   connected or taken away while the program runs. */
static const char *const pad_names[] = {"pad_a", "pad_b", "pad_x", "pad_y", "pad_l1", "pad_r1", "pad_l2", "pad_r2", "pad_l3", "pad_r3", "pad_select", "pad_start", "pad_up", "pad_down", "pad_left", "pad_right"};
enum { PAD_A, PAD_B, PAD_X, PAD_Y, PAD_L1, PAD_R1, PAD_L2, PAD_R2, PAD_L3, PAD_R3, PAD_SELECT, PAD_START, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_BUTTONS };

static double sticks[4];              /* left x and y, right x and y; y goes down, as in the window */
static uint32_t pad_held;             /* the buttons that are down, a bit for each */

/* Sticks that nobody touches are never exactly in the middle. */
static double stick(double value) {
    double size = fabs(value);
    if (!(size > 0.15)) return 0;
    if (size > 1) size = 1;
    return copysign((size - 0.15) / 0.85, value);
}

static void pad_changed(uint32_t buttons, double x, double y, double right_x, double right_y) {
    for (int i = 0; i < PAD_BUTTONS; i++)
        if ((buttons ^ pad_held) >> i & 1) key_changed(pad_names[i], buttons >> i & 1);
    pad_held = buttons;
    sticks[0] = stick(x), sticks[1] = stick(y), sticks[2] = stick(right_x), sticks[3] = stick(right_y);
}

#if defined(__wasm__)
static void read_pad(void) {
    double places[4] = {0};
    int buttons = page_pad(places);
    pad_changed(buttons < 0 ? 0 : (uint32_t)buttons, places[0], places[1], places[2], places[3]);
}
#elif defined(_WIN32)
/* XInput, which is in Windows. The program only looks for it when it runs, so it need not be linked. */
typedef struct { DWORD number; WORD buttons; BYTE left, right; SHORT x, y, right_x, right_y; } PadState;

static void read_pad(void) {
    static DWORD (WINAPI *get_state)(DWORD, PadState *);
    static bool is_loaded;
    static int found = -1;
    static double look_again;
    if (!is_loaded) {
        is_loaded = true;
        HMODULE library = LoadLibraryExA("xinput1_4.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!library) library = LoadLibraryExA("xinput9_1_0.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (library) get_state = (DWORD (WINAPI *)(DWORD, PadState *))(void *)GetProcAddress(library, "XInputGetState");
    }
    if (!get_state) return;
    PadState state = {0};
    if (found >= 0 && get_state((DWORD)found, &state)) {
        found = -1;
        pad_changed(0, 0, 0, 0, 0);
    }
    if (found < 0) {
        /* asking for a gamepad that is not there takes long, so not for each picture */
        if (system_time() < look_again) return;
        look_again = system_time() + 2;
        for (int i = 0; i < 4 && found < 0; i++) if (!get_state((DWORD)i, &state)) found = i;
        if (found < 0) return;
    }
    static const struct { WORD bit; int button; } known[] = {
        {0x1000, PAD_A}, {0x2000, PAD_B}, {0x4000, PAD_X}, {0x8000, PAD_Y}, {0x100, PAD_L1}, {0x200, PAD_R1}, {0x40, PAD_L3}, {0x80, PAD_R3},
        {0x20, PAD_SELECT}, {0x10, PAD_START}, {1, PAD_UP}, {2, PAD_DOWN}, {4, PAD_LEFT}, {8, PAD_RIGHT}};
    uint32_t buttons = (uint32_t)(state.left > 60) << PAD_L2 | (uint32_t)(state.right > 60) << PAD_R2;
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) if (state.buttons & known[i].bit) buttons |= 1u << known[i].button;
    pad_changed(buttons, state.x / 32767.0, -state.y / 32767.0, state.right_x / 32767.0, -state.right_y / 32767.0);
}

#elif defined(__APPLE__)
#include <dlfcn.h>

static void read_pad_here(void *unused) {
    (void)unused;
    static bool is_loaded;
    if (!is_loaded) {
        is_loaded = true;
        dlopen("/System/Library/Frameworks/GameController.framework/GameController", RTLD_LAZY);
    }
    Class kind = objc_getClass("GCController");
    if (!kind) return;
    void *pool = objc_autoreleasePoolPush();
    id all = SEND(id, kind, "controllers"), pad = NULL;
    unsigned long count = all ? SEND(unsigned long, all, "count") : 0;
    for (unsigned long i = 0; i < count && !pad; i++) pad = SEND(id, SEND1(id, all, "objectAtIndex:", unsigned long, i), "extendedGamepad");
    uint32_t buttons = 0;
    float axes[4] = {0, 0, 0, 0};
    if (pad) {
        static const char *const parts[] = {"buttonA", "buttonB", "buttonX", "buttonY", "leftShoulder", "rightShoulder", "leftTrigger", "rightTrigger",
            "leftThumbstickButton", "rightThumbstickButton", "buttonOptions", "buttonMenu", "up", "down", "left", "right"};
        id cross = SEND(id, pad, "dpad");
        for (int i = 0; i < PAD_BUTTONS; i++) {
            id owner = i >= PAD_UP ? cross : pad;
            /* older versions of macOS do not know all of them */
            if (!owner || !SEND1(signed char, owner, "respondsToSelector:", SEL, sel_registerName(parts[i]))) continue;
            id button = SEND(id, owner, parts[i]);
            if (button && SEND(signed char, button, "isPressed")) buttons |= 1u << i;
        }
        for (int i = 0; i < 4; i++) {
            id thumb = SEND(id, pad, i < 2 ? "leftThumbstick" : "rightThumbstick");
            id axis = thumb ? SEND(id, thumb, i % 2 ? "yAxis" : "xAxis") : NULL;
            if (axis) axes[i] = SEND(float, axis, "value");
        }
    }
    pad_changed(buttons, axes[0], -axes[1], axes[2], -axes[3]);
    objc_autoreleasePoolPop(pool);
}

static void read_pad(void) { in_first_thread(read_pad_here, NULL); }

#else
#include <errno.h>
#include <fcntl.h>
#include <linux/joystick.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int pad_file = -1;
static uint16_t pad_buttons[KEY_MAX - BTN_MISC + 1];
static uint8_t pad_axes[ABS_CNT];
static bool swaps_x;                  /* PlayStation gamepads have the button at the top where others have x */
static uint32_t pad_down;
static double pad_values[ABS_CNT];

static void open_pad(void) {
    for (int i = 0; i < 4 && pad_file < 0; i++) {
        char path[32], name[128] = "";
        snprintf(path, sizeof path, "/dev/input/js%d", i);
        pad_file = open(path, O_RDONLY | O_NONBLOCK);
        if (pad_file < 0) continue;
        memset(pad_buttons, 0, sizeof pad_buttons);
        memset(pad_axes, 0, sizeof pad_axes);
        memset(pad_values, 0, sizeof pad_values);
        pad_down = 0;
        ioctl(pad_file, JSIOCGBTNMAP, pad_buttons);
        ioctl(pad_file, JSIOCGAXMAP, pad_axes);
        if (ioctl(pad_file, JSIOCGNAME(sizeof name - 1), name) < 0) name[0] = 0;
        swaps_x = strstr(name, "Sony") || strstr(name, "PLAYSTATION") || strstr(name, "PlayStation") || strstr(name, "DualS") || !strcmp(name, "Wireless Controller");
    }
}

static int button_of(int code) {
    switch (code) {
    case BTN_A: return PAD_A;
    case BTN_B: return PAD_B;
    case BTN_X: return swaps_x ? PAD_Y : PAD_X;
    case BTN_Y: return swaps_x ? PAD_X : PAD_Y;
    case BTN_TL: return PAD_L1;
    case BTN_TR: return PAD_R1;
    case BTN_TL2: return PAD_L2;
    case BTN_TR2: return PAD_R2;
    case BTN_THUMBL: return PAD_L3;
    case BTN_THUMBR: return PAD_R3;
    case BTN_SELECT: return PAD_SELECT;
    case BTN_START: return PAD_START;
    case BTN_DPAD_UP: return PAD_UP;
    case BTN_DPAD_DOWN: return PAD_DOWN;
    case BTN_DPAD_LEFT: return PAD_LEFT;
    case BTN_DPAD_RIGHT: return PAD_RIGHT;
    }
    return -1;
}

static void read_pad(void) {
    static double look_again;
    if (pad_file < 0) {
        if (system_time() < look_again) return;
        look_again = system_time() + 2;
        open_pad();
        if (pad_file < 0) return;
    }
    struct js_event event;
    ssize_t size;
    while ((size = read(pad_file, &event, sizeof event)) == (ssize_t)sizeof event) {
        int kind = event.type & ~JS_EVENT_INIT;
        if (kind == JS_EVENT_BUTTON) {
            int button = button_of(pad_buttons[event.number]);
            if (button >= 0) pad_down = (pad_down & ~(1u << button)) | (uint32_t)(event.value != 0) << button;
        } else if (kind == JS_EVENT_AXIS && event.number < ABS_CNT && pad_axes[event.number] < ABS_CNT) {
            pad_values[pad_axes[event.number]] = event.value / 32767.0;
        }
    }
    if (size == 0 || (size < 0 && errno != EAGAIN && errno != EINTR)) {   /* it was taken away */
        close(pad_file);
        pad_file = -1;
        pad_changed(0, 0, 0, 0, 0);
        return;
    }
    uint32_t buttons = pad_down;
    if (pad_values[ABS_HAT0X] < -0.5) buttons |= 1u << PAD_LEFT;
    if (pad_values[ABS_HAT0X] > 0.5) buttons |= 1u << PAD_RIGHT;
    if (pad_values[ABS_HAT0Y] < -0.5) buttons |= 1u << PAD_UP;
    if (pad_values[ABS_HAT0Y] > 0.5) buttons |= 1u << PAD_DOWN;
    /* triggers rest at -1; before the first event they are 0 */
    if (pad_values[ABS_Z] > 0.1) buttons |= 1u << PAD_L2;
    if (pad_values[ABS_RZ] > 0.1) buttons |= 1u << PAD_R2;
    pad_changed(buttons, pad_values[ABS_X], pad_values[ABS_Y], pad_values[ABS_RX], pad_values[ABS_RY]);
}
#endif
