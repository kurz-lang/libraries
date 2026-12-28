/* The C side of the window package: one window with a picture of pixels, and the keys and the mouse.
   Each system has four functions: system_open, system_show (which also takes in the events), system_close and
   system_time. Started from the ideas of fenster by Serge Zaitsev (MIT). */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "letters.h"

static uint32_t *pixels;              /* the picture: 0xRRGGBB for each pixel */
static uint32_t *enlarged;            /* the same, as large as the window, for Linux and Mac */
static uint32_t *wide_line;           /* room for one line of an enlarged picture */
static int width, height, scale;
static bool is_open, is_closed, is_test;
static int mouse_x, mouse_y;
static bool is_mouse_held;             /* it is hidden and stays in the window, and only how far it moves counts */
static int moved_x, moved_y;
static double last_time, frame_time;
static int open_count;
static bool (*show_with)(void);       /* of the package space, which shows the picture with the graphics card */
static bool is_on_card;               /* the card shows the picture, see card.h */
static void card_show(void);

/* The keys that are down, by name, and those that went down since the last picture */
#define MOST_KEYS 48
static char held[MOST_KEYS][16], fresh[MOST_KEYS][16];
static int held_count, fresh_count;

static int place_of(char keys[][16], int count, const char *name) {
    for (int i = 0; i < count; i++)
        if (!strcmp(keys[i], name)) return i;
    return -1;
}

static void key_changed(const char *name, bool is_down) {
    if (!name || !*name || strlen(name) > 15) return;
    int place = place_of(held, held_count, name);
    if (is_down && place < 0) {
        if (held_count < MOST_KEYS) strcpy(held[held_count++], name);
        if (fresh_count < MOST_KEYS) strcpy(fresh[fresh_count++], name);
    } else if (!is_down && place >= 0) {
        held_count--;
        if (place != held_count) strcpy(held[place], held[held_count]);
    }
}

#if !defined(__wasm__)
static const char *letter_name(int c) {
    static char name[2];
    if (c >= 'A' && c <= 'Z') c += 32;
    name[0] = (char)(c > 32 && c < 127 ? c : 0);
    return name;
}
#endif

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static HWND window;

static const char *key_name(int code) {
    static char name[4];
    switch (code) {
    case VK_LEFT: return "left";
    case VK_RIGHT: return "right";
    case VK_UP: return "up";
    case VK_DOWN: return "down";
    case VK_SPACE: return "space";
    case VK_RETURN: return "enter";
    case VK_ESCAPE: return "escape";
    case VK_TAB: return "tab";
    case VK_BACK: return "backspace";
    case VK_DELETE: return "delete";
    case VK_HOME: return "home";
    case VK_END: return "end";
    case VK_PRIOR: return "page_up";
    case VK_NEXT: return "page_down";
    case VK_SHIFT: return "shift";
    case VK_CONTROL: return "ctrl";
    case VK_MENU: return "alt";
    }
    if (code >= VK_F1 && code <= VK_F12) {
        snprintf(name, sizeof name, "f%d", code - VK_F1 + 1);
        return name;
    }
    return letter_name((int)(MapVirtualKeyA((UINT)code, MAPVK_VK_TO_CHAR) & 0x7f));
}

static LRESULT CALLBACK on_event(HWND place, UINT kind, WPARAM first, LPARAM second) {
    switch (kind) {
    case WM_CLOSE:
        is_closed = true;
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC screen = BeginPaint(place, &paint);
        if (show_with || is_on_card) {
            EndPaint(place, &paint);
            return 0;
        }
        BITMAPINFO info = {{sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0}, {{0, 0, 0, 0}}};
        SetStretchBltMode(screen, COLORONCOLOR);
        StretchDIBits(screen, 0, 0, width * scale, height * scale, 0, 0, width, height, pixels, &info, DIB_RGB_COLORS, SRCCOPY);
        EndPaint(place, &paint);
        return 0;
    }
    case WM_KEYDOWN: case WM_SYSKEYDOWN: case WM_KEYUP: case WM_SYSKEYUP:
        key_changed(key_name((int)first), kind == WM_KEYDOWN || kind == WM_SYSKEYDOWN);
        if (first == VK_F4 && kind == WM_SYSKEYDOWN) break;
        return 0;
    case WM_KILLFOCUS:
        held_count = 0;
        return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONUP:
        if (kind == WM_LBUTTONDOWN) SetCapture(place);
        else ReleaseCapture();
        key_changed("click", kind == WM_LBUTTONDOWN);
        return 0;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP:
        key_changed("right_click", kind == WM_RBUTTONDOWN);
        return 0;
    case WM_MOUSEMOVE:
        mouse_x = (int)(short)LOWORD(second) / scale;
        mouse_y = (int)(short)HIWORD(second) / scale;
        return 0;
    }
    return DefWindowProcW(place, kind, first, second);
}

static const char *system_open(const char *title) {
    static bool is_known;
    wchar_t name[256] = L"";
    MultiByteToWideChar(CP_UTF8, 0, title, -1, name, 256);
    name[255] = 0;
    HINSTANCE program = GetModuleHandleW(NULL);
    if (!is_known) {
        WNDCLASSW kind = {0};
        kind.lpfnWndProc = on_event;
        kind.hInstance = program;
        kind.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        kind.lpszClassName = L"KurzWindow";
        is_known = RegisterClassW(&kind) != 0;
    }
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT size = {0, 0, width * scale, height * scale};
    AdjustWindowRect(&size, style, FALSE);
    window = CreateWindowExW(0, L"KurzWindow", name, style, CW_USEDEFAULT, CW_USEDEFAULT, size.right - size.left, size.bottom - size.top, NULL, NULL, program, NULL);
    if (!window) return "Windows cannot open it";
    ShowWindow(window, SW_SHOWNORMAL);
    return "";
}

static void system_show(void) {
    if (is_on_card) card_show();
    else if (!show_with || !show_with()) InvalidateRect(window, NULL, FALSE);
    MSG event;
    while (PeekMessageW(&event, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&event);
        DispatchMessageW(&event);
    }
}

static void system_hold(bool is_held) {
    ShowCursor(!is_held);
    POINT middle = {width * scale / 2, height * scale / 2};
    ClientToScreen(window, &middle);
    if (is_held) SetCursorPos(middle.x, middle.y);
}

/* How far the mouse went from the middle, and back to it */
static void system_moved(void) {
    POINT middle = {width * scale / 2, height * scale / 2}, place;
    if (GetForegroundWindow() != window || !ClientToScreen(window, &middle) || !GetCursorPos(&place)) return;
    moved_x = place.x - middle.x, moved_y = place.y - middle.y;
    if (moved_x || moved_y) SetCursorPos(middle.x, middle.y);
}

static void system_close(void) { DestroyWindow(window); }
void *kurz_window_system(int part) { return part ? NULL : window; }

static double system_time(void) {
    LARGE_INTEGER often, count;
    QueryPerformanceFrequency(&often);
    QueryPerformanceCounter(&count);
    return (double)count.QuadPart / (double)often.QuadPart;
}

static void system_wait(double seconds) { Sleep((DWORD)(seconds * 1000)); }

#elif defined(__wasm__)
/* In a browser, web.js of Kurz has the window. The program runs in a worker, which may wait. */
#define FROM_PAGE(name) __attribute__((import_module("kurz"), import_name(name)))
FROM_PAGE("open") extern void page_open(const char *title, int width, int height, int scale);
FROM_PAGE("close") extern void page_close(void);
/* Changes the size to one that has the shape of the page, with both sides at least as long */
FROM_PAGE("fill") extern void page_fill(int *width, int *height);
FROM_PAGE("show") extern void page_show(const uint32_t *pixels, int width, int height);
FROM_PAGE("time") extern double page_time(void);
FROM_PAGE("next") extern void page_next(double seconds); /* waits until the next picture may be shown */
/* 0: nothing more, 1: the key "name" is down if values[0], 2: the mouse is at values, 3: another window is in front */
FROM_PAGE("event") extern int page_event(char *name, int *values);
FROM_PAGE("hold") extern void page_hold(bool is_held);
FROM_PAGE("moved") extern void page_moved(int *x, int *y);
/* The buttons that are down, in the order of pad_names, or -1 without a gamepad */
FROM_PAGE("pad") extern int page_pad(double *sticks);
/* On touch screens, the page has buttons for the keys that a program asks for */
FROM_PAGE("asks") extern void page_asks(const char *name);
static void asks(const char *name) {
    static char known[MOST_KEYS][16];
    static int count;
    if (place_of(known, count, name) >= 0 || count == MOST_KEYS || strlen(name) > 15 || !strncmp(name, "pad_", 4)) return;
    strcpy(known[count++], name);
    page_asks(name);
}

static const char *system_open(const char *title) {
    page_open(title, width, height, scale);
    return "";
}

static void system_show(void) {
    char name[16];
    int values[2];
    page_show(pixels, width, height);
    for (int kind; (kind = page_event(name, values));) {
        if (kind == 1) key_changed(name, values[0]);
        else if (kind == 2) mouse_x = values[0], mouse_y = values[1];
        else held_count = 0;
    }
}

static void system_hold(bool is_held) { page_hold(is_held); }
static void system_moved(void) { page_moved(&moved_x, &moved_y); }
static void system_close(void) { page_close(); }
static double system_time(void) { return page_time(); }
void *kurz_window_system(int part) { (void)part; return NULL; }

#else
#include <time.h>

static double system_time(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

static void system_wait(double seconds) {
    struct timespec time = {(time_t)seconds, (long)((seconds - (double)(time_t)seconds) * 1e9)};
    nanosleep(&time, NULL);
}

static void enlarge(void) {
    for (int y = 0; y < height * scale; y++) {
        uint32_t *line = enlarged + (size_t)y * (size_t)(width * scale);
        if (y % scale) {
            memcpy(line, line - width * scale, (size_t)(width * scale) * 4);
            continue;
        }
        for (int x = 0; x < width; x++)
            for (int i = 0; i < scale; i++) *line++ = pixels[(y / scale) * width + x];
    }
}

#if defined(__APPLE__)
void *kurz_window_system(int part) { (void)part; return NULL; }     /* the processor draws */
extern int CGAssociateMouseAndMouseCursorPosition(unsigned int);
extern int CGDisplayHideCursor(uint32_t);
extern int CGDisplayShowCursor(uint32_t);
extern void CGGetLastMouseDelta(int32_t *, int32_t *);
static void system_hold(bool is_held) {
    CGAssociateMouseAndMouseCursorPosition(!is_held);
    if (is_held) CGDisplayHideCursor(0);
    else CGDisplayShowCursor(0);
}
static void system_moved(void) {
    int32_t x = 0, y = 0;
    CGGetLastMouseDelta(&x, &y);
    moved_x = x, moved_y = y;
}
/* Mac: AppKit through the functions of Objective-C, declared here so that no headers of Apple are needed */
typedef struct objc_object *id;
typedef struct objc_selector *SEL;
typedef struct objc_class *Class;
typedef struct { double x, y; } Point;
typedef struct { double x, y, width, height; } Rect;
extern void objc_msgSend(void);
extern Class objc_getClass(const char *);
extern SEL sel_registerName(const char *);
extern Class objc_allocateClassPair(Class, const char *, size_t);
extern void objc_registerClassPair(Class);
extern signed char class_addMethod(Class, SEL, void (*)(void), const char *);
extern void *objc_autoreleasePoolPush(void);
extern void objc_autoreleasePoolPop(void *);
extern void *CGColorSpaceCreateDeviceRGB(void);
extern void *CGDataProviderCreateWithData(void *, const void *, size_t, void *);
extern void *CGImageCreate(size_t, size_t, size_t, size_t, size_t, void *, uint32_t, void *, const double *, bool, int);
extern void CGContextDrawImage(void *, Rect, void *);
extern void CGImageRelease(void *);
extern void CGDataProviderRelease(void *);
extern void CGColorSpaceRelease(void *);

#define SEND(result, thing, name) ((result (*)(id, SEL))objc_msgSend)((id)(thing), sel_registerName(name))
#define SEND1(result, thing, name, A, a) ((result (*)(id, SEL, A))objc_msgSend)((id)(thing), sel_registerName(name), a)

static id app, window, view;

/* A Mac only lets the first thread of a program show windows. Kurz programs run in another one, and Kurz says in
   KURZ_FIRST_THREAD where work for the first one goes. */
#include <pthread.h>
#include <unistd.h>
typedef struct {
    void (*work)(void *);
    void *input;
    pthread_mutex_t lock;
    pthread_cond_t changed;
} FirstThread;

static bool in_first_thread(void (*work)(void *), void *input) {
    const char *text = getenv("KURZ_FIRST_THREAD");
    int process;
    void *place;
    if (!text || sscanf(text, "%d:%p", &process, &place) != 2 || process != (int)getpid()) return false;
    FirstThread *first = place;
    pthread_mutex_lock(&first->lock);
    first->input = input;
    first->work = work;
    pthread_cond_broadcast(&first->changed);
    while (first->work) pthread_cond_wait(&first->changed, &first->lock);
    pthread_mutex_unlock(&first->lock);
    return true;
}

static void draw_view(id self, SEL name, Rect part) {
    (void)self, (void)name, (void)part;
    void *context = SEND(void *, SEND(id, objc_getClass("NSGraphicsContext"), "currentContext"), "CGContext");
    size_t w = (size_t)(width * scale), h = (size_t)(height * scale);
    void *space = CGColorSpaceCreateDeviceRGB(), *data = CGDataProviderCreateWithData(NULL, enlarged, w * h * 4, NULL);
    void *image = CGImageCreate(w, h, 8, 32, w * 4, space, 6 | (2 << 12) /* no alpha first, 32 bits little */, data, NULL, false, 0);
    Rect all = {0, 0, (double)w, (double)h};
    CGContextDrawImage(context, all, image);
    CGImageRelease(image);
    CGDataProviderRelease(data);
    CGColorSpaceRelease(space);
}

static signed char should_close(id self, SEL name, id sender) {
    (void)self, (void)name, (void)sender;
    is_closed = true;
    return 0;
}

static id words(const char *text) { return SEND1(id, objc_getClass("NSString"), "stringWithUTF8String:", const char *, text); }

static const char *open_here(const char *title) {
    static Class view_kind, watcher_kind;
    void *pool = objc_autoreleasePoolPush();
    app = SEND(id, objc_getClass("NSApplication"), "sharedApplication");
    if (!app) return "macOS has no screen for it";
    SEND1(signed char, app, "setActivationPolicy:", long, 0);
    if (!view_kind) {
        view_kind = objc_allocateClassPair(objc_getClass("NSView"), "KurzView", 0);
        class_addMethod(view_kind, sel_registerName("drawRect:"), (void (*)(void))draw_view, "v@:{CGRect={CGPoint=dd}{CGSize=dd}}");
        objc_registerClassPair(view_kind);
        watcher_kind = objc_allocateClassPair(objc_getClass("NSObject"), "KurzWatcher", 0);
        class_addMethod(watcher_kind, sel_registerName("windowShouldClose:"), (void (*)(void))should_close, "c@:@");
        objc_registerClassPair(watcher_kind);
    }
    Rect size = {0, 0, width * scale, height * scale};
    window = ((id (*)(id, SEL, Rect, unsigned long, unsigned long, signed char))objc_msgSend)(SEND(id, objc_getClass("NSWindow"), "alloc"), sel_registerName("initWithContentRect:styleMask:backing:defer:"), size, 7, 2, 0);
    if (!window) return "macOS cannot open it";
    SEND1(void, window, "setReleasedWhenClosed:", signed char, 0);
    SEND1(void, window, "setDelegate:", id, SEND(id, SEND(id, watcher_kind, "alloc"), "init"));
    view = SEND(id, SEND(id, view_kind, "alloc"), "init");
    SEND1(void, window, "setContentView:", id, view);
    SEND1(void, window, "setTitle:", id, words(title));
    SEND(void, window, "center");
    SEND1(void, window, "makeKeyAndOrderFront:", id, NULL);
    SEND(void, app, "finishLaunching");
    SEND1(void, app, "activateIgnoringOtherApps:", signed char, 1);
    objc_autoreleasePoolPop(pool);
    return "";
}

static void open_work(void *text) { *(const char **)text = open_here(*(const char **)text); }

static const char *system_open(const char *title) {
    return in_first_thread(open_work, &title) ? title : "this version of Kurz is too old for it";
}

static const char *key_name(int code, id event) {
    static const struct { int code; const char *name; } known[] = {
        {123, "left"}, {124, "right"}, {126, "up"}, {125, "down"}, {49, "space"}, {36, "enter"}, {76, "enter"}, {53, "escape"}, {48, "tab"},
        {51, "backspace"}, {117, "delete"}, {115, "home"}, {119, "end"}, {116, "page_up"}, {121, "page_down"},
        {122, "f1"}, {120, "f2"}, {99, "f3"}, {118, "f4"}, {96, "f5"}, {97, "f6"}, {98, "f7"}, {100, "f8"}, {101, "f9"}, {109, "f10"}, {103, "f11"}, {111, "f12"}};
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++)
        if (known[i].code == code) return known[i].name;
    id letters = SEND(id, event, "charactersIgnoringModifiers");
    const char *text = letters ? SEND(const char *, letters, "UTF8String") : NULL;
    return text ? letter_name((unsigned char)*text) : "";
}

static void show_here(void *unused) {
    (void)unused;
    void *pool = objc_autoreleasePoolPush();
    enlarge();
    SEND1(void, view, "setNeedsDisplay:", signed char, 1);
    for (;;) {
        id event = ((id (*)(id, SEL, unsigned long, id, id, signed char))objc_msgSend)(app, sel_registerName("nextEventMatchingMask:untilDate:inMode:dequeue:"), ~0ul, NULL, words("kCFRunLoopDefaultMode"), 1);
        if (!event) break;
        unsigned long kind = SEND(unsigned long, event, "type"), with = SEND(unsigned long, event, "modifierFlags");
        if (kind == 1 || kind == 2) key_changed("click", kind == 1);
        else if (kind == 3 || kind == 4) key_changed("right_click", kind == 3);
        if (kind == 5 || kind == 6 || kind == 7 || kind == 1) {
            Point place = SEND(Point, event, "locationInWindow");
            mouse_x = (int)place.x / scale;
            mouse_y = (int)((double)(height * scale) - place.y) / scale;
        }
        if (kind == 10 || kind == 11) {
            key_changed(key_name(SEND(unsigned short, event, "keyCode"), event), kind == 10);
            if (!(with & (1 << 20))) continue;    /* without this, each key makes a sound; Command+Q still works */
        }
        if (kind == 12) {
            key_changed("shift", with & (1 << 17));
            key_changed("ctrl", with & (1 << 18));
            key_changed("alt", with & (1 << 19));
        }
        SEND1(void, app, "sendEvent:", id, event);
    }
    if (!SEND(signed char, window, "isKeyWindow")) held_count = 0;
    SEND(void, window, "displayIfNeeded");
    objc_autoreleasePoolPop(pool);
}

static void close_here(void *unused) {
    (void)unused;
    SEND(void, window, "close");
}

static void system_show(void) { in_first_thread(show_here, NULL); }
static void system_close(void) { in_first_thread(close_here, NULL); }

#else
#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

static Display *display;
static Window window;
static GC pen;
static XImage *image;
static Atom close_message;

static const char *system_open(const char *title) {
    display = XOpenDisplay(NULL);
    if (!display) return "there is no screen for it; on a server, programs with a window need xvfb-run";
    int screen = DefaultScreen(display);
    unsigned int w = (unsigned int)(width * scale), h = (unsigned int)(height * scale);
    window = XCreateSimpleWindow(display, RootWindow(display, screen), 0, 0, w, h, 0, 0, 0);
    pen = XCreateGC(display, window, 0, NULL);
    XSelectInput(display, window, ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | FocusChangeMask);
    XStoreName(display, window, title);
    XChangeProperty(display, window, XInternAtom(display, "_NET_WM_NAME", False), XInternAtom(display, "UTF8_STRING", False), 8, PropModeReplace, (const unsigned char *)title, (int)strlen(title));
    XSizeHints *hints = XAllocSizeHints();
    hints->flags = PMinSize | PMaxSize;
    hints->min_width = hints->max_width = (int)w;
    hints->min_height = hints->max_height = (int)h;
    XSetWMNormalHints(display, window, hints);
    XFree(hints);
    close_message = XInternAtom(display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(display, window, &close_message, 1);
    XkbSetDetectableAutoRepeat(display, True, NULL);    /* a held key does not go up for each repeat */
    XMapWindow(display, window);
    if (DefaultDepth(display, screen) < 24) return "the screen has too few colors";
    image = XCreateImage(display, DefaultVisual(display, screen), (unsigned int)DefaultDepth(display, screen), ZPixmap, 0, (char *)enlarged, w, h, 32, 0);
    return image ? "" : "the screen cannot show it";
}

static const char *key_name(XKeyEvent *event) {
    static char name[4];
    KeySym key = XkbKeycodeToKeysym(display, (KeyCode)event->keycode, 0, 0);
    switch (key) {
    case XK_Left: return "left";
    case XK_Right: return "right";
    case XK_Up: return "up";
    case XK_Down: return "down";
    case XK_space: return "space";
    case XK_Return: case XK_KP_Enter: return "enter";
    case XK_Escape: return "escape";
    case XK_Tab: return "tab";
    case XK_BackSpace: return "backspace";
    case XK_Delete: return "delete";
    case XK_Home: return "home";
    case XK_End: return "end";
    case XK_Page_Up: return "page_up";
    case XK_Page_Down: return "page_down";
    case XK_Shift_L: case XK_Shift_R: return "shift";
    case XK_Control_L: case XK_Control_R: return "ctrl";
    case XK_Alt_L: case XK_Alt_R: return "alt";
    }
    if (key >= XK_F1 && key <= XK_F12) {
        snprintf(name, sizeof name, "f%d", (int)(key - XK_F1 + 1));
        return name;
    }
    return key < 127 ? letter_name((int)key) : "";
}

static void system_show(void) {
    if (is_on_card) card_show();
    else if (!show_with || !show_with()) {
        enlarge();
        XPutImage(display, window, pen, image, 0, 0, 0, 0, (unsigned int)(width * scale), (unsigned int)(height * scale));
    }
    XFlush(display);
    while (XPending(display)) {
        XEvent event;
        XNextEvent(display, &event);
        switch (event.type) {
        case KeyPress: case KeyRelease: key_changed(key_name(&event.xkey), event.type == KeyPress); break;
        case FocusOut: held_count = 0; break;
        case ButtonPress: case ButtonRelease:
            if (event.xbutton.button == 1) key_changed("click", event.type == ButtonPress);
            if (event.xbutton.button == 3) key_changed("right_click", event.type == ButtonPress);
            break;
        case MotionNotify:
            mouse_x = event.xmotion.x / scale;
            mouse_y = event.xmotion.y / scale;
            break;
        case ClientMessage:
            if ((Atom)event.xclient.data.l[0] == close_message) is_closed = true;
        }
    }
}

static void system_hold(bool is_held) {
    if (!is_held) {
        XUndefineCursor(display, window);
        return;
    }
    char nothing[1] = {0};
    XColor black = {0};
    Pixmap dot = XCreateBitmapFromData(display, window, nothing, 1, 1);
    Cursor hidden = XCreatePixmapCursor(display, dot, dot, &black, &black, 0, 0);
    XDefineCursor(display, window, hidden);
    XFreeCursor(display, hidden);
    XFreePixmap(display, dot);
    XWarpPointer(display, None, window, 0, 0, 0, 0, width * scale / 2, height * scale / 2);
}

static void system_moved(void) {
    Window focus, root, child;
    int state, x, y, root_x, root_y;
    unsigned int buttons;
    XGetInputFocus(display, &focus, &state);
    if (focus != window || !XQueryPointer(display, window, &root, &child, &root_x, &root_y, &x, &y, &buttons)) return;
    moved_x = x - width * scale / 2, moved_y = y - height * scale / 2;
    if (moved_x || moved_y) XWarpPointer(display, None, window, 0, 0, 0, 0, width * scale / 2, height * scale / 2);
}

static void system_close(void) {
    XDestroyWindow(display, window);
    XCloseDisplay(display);
}
void *kurz_window_system(int part) { return part ? (void *)(uintptr_t)window : display; }
#endif
#endif

#include "pad.h"
#include "card.h"

/* A scene that draws more than 2.5 million pixels of pictures each time, for 20 pictures, takes the processor 4 ms or more.
   Then the graphics card draws. See-through pixels take three times as long, and count so. */
static int64_t work;
static int heavy_count, sent_count;
static bool card_failed;
static void count_work(void) {
    heavy_count = work > 2500000 ? heavy_count + 1 : 0;
    /* Pictures that change each time, as in an emulator, take longer to send to the card than to draw here */
    sent_count = card_sent > 1000000 ? sent_count + 1 : 0;
    work = card_sent = 0;
    if (is_on_card && sent_count == 20 && card_wish == 0) card_read();
    if (is_on_card || show_with || is_test || card_failed || card_wish < 0 || (card_wish == 0 && heavy_count < 20)) return;
    is_on_card = card_start();
    card_failed = !is_on_card;
}

void kurz_window_hold(bool wants) {
    if (!is_open || wants == is_mouse_held) return;
    is_mouse_held = wants;
    moved_x = moved_y = 0;
    if (!is_test) system_hold(wants);
}
int64_t kurz_window_moved(int64_t part) { return part ? moved_y : moved_x; }

void kurz_window_close(void) {
    kurz_window_hold(false);
    bool was_open = is_open;
    is_open = false;
    if (is_on_card) card_close();
    is_on_card = card_failed = false;
    work = card_sent = heavy_count = sent_count = 0;
    if (show_with) show_with();                          /* a last time: it sees that there is no picture, and lets go of the window */
    show_with = NULL;
    if (was_open && !is_test) system_close();
    held_count = fresh_count = 0;
}

void kurz_window_test(void) {
    kurz_window_close();
    is_test = true;
}

/* "" if it worked, otherwise why not */
/* In a browser, a window may fill the page. Elsewhere it keeps its size. */
static bool fills;
static int least_width, least_height;
void kurz_window_fills(bool wish) { fills = wish; }
int64_t kurz_window_size(int64_t part) { return part ? height : width; }

const char *kurz_window_open(const char *title, int64_t w, int64_t h, int64_t times) {
    if (is_open) return "there is already a window";
    least_width = (int)w, least_height = (int)h;
#ifdef __wasm__
    if (fills && !is_test) {
        int wide = least_width, high = least_height;
        page_fill(&wide, &high);
        w = wide, h = high;
    }
#endif
    width = (int)w, height = (int)h, scale = (int)times;
    free(pixels);
    free(enlarged);
    free(wide_line);
    wide_line = calloc((size_t)w, 4);
    pixels = calloc((size_t)(w * h), 4);
    enlarged = calloc((size_t)(w * h * times * times), 4);
    if (!pixels || !enlarged || !wide_line) return "there is not enough memory";
    is_closed = false;
    mouse_x = mouse_y = 0;
    pad_held = 0;
    memset(sticks, 0, sizeof sticks);
    const char *problem = is_test ? "" : system_open(title);
    is_open = !*problem;
    open_count++;
    last_time = 0;
    return problem;
}

/* Shows the picture and waits for the time of the next one. False when the window is closed. */
bool kurz_window_next(double each_second) {
    if (!is_open) return false;
    fresh_count = 0;
    moved_x = moved_y = 0;
    if (is_test) {
        frame_time = 1 / each_second;
        return !is_closed;
    }
#ifdef __wasm__
    page_next(1 / each_second);
#else
    double wanted = last_time + 1 / each_second;
    for (double left; (left = wanted - system_time()) > 0;)
        if (left > 0.002) system_wait(left - 0.0015);    /* the rest without waiting, as waiting is not that exact */
#endif
    double now = system_time();
    frame_time = last_time ? now - last_time : 1 / each_second;
    if (frame_time > 0.25) frame_time = 0.25;            /* after a pause, things do not jump */
    last_time = now;
    count_work();
    system_show();
#ifdef __wasm__
    if (fills) {                                         /* the page has another shape: a phone was turned */
        int wide = least_width, high = least_height;
        page_fill(&wide, &high);
        if (wide != width || high != height) {
            uint32_t *new_pixels = calloc((size_t)wide * (size_t)high, 4), *new_line = calloc((size_t)wide, 4);
            if (new_pixels && new_line) {
                free(pixels), free(wide_line);
                pixels = new_pixels, wide_line = new_line, width = wide, height = high;
                system_open("");
            } else free(new_pixels), free(new_line);
        }
    }
#endif
    if (is_mouse_held) system_moved();
    read_pad();
    if (is_closed) kurz_window_close();
    return is_open;
}

double kurz_window_seconds(void) { return frame_time; }
double kurz_window_stick(int64_t part) { return part >= 0 && part < 4 ? sticks[part] : 0; }
int64_t kurz_window_mouse(int64_t part) { return part ? mouse_y : mouse_x; }
#ifndef __wasm__
#define asks(name)
#endif
bool kurz_window_held(const char *name) {
    asks(name);
    return place_of(held, held_count, name) >= 0;
}
bool kurz_window_pressed(const char *name) {
    asks(name);
    return place_of(fresh, fresh_count, name) >= 0;
}

/* In a test: a key goes down or up, or the mouse goes somewhere */
void kurz_window_key(const char *name, bool is_down) { key_changed(name, is_down); }
void kurz_window_move(int64_t x, int64_t y) {
    if (is_mouse_held) moved_x += (int)x - mouse_x, moved_y += (int)y - mouse_y;
    mouse_x = (int)x, mouse_y = (int)y;
}
void kurz_window_set_stick(int64_t part, double value) { if (part >= 0 && part < 4) sticks[part] = value; }

/* A color such as #ff8800, #f80 or a name as a number, or -1 */
int64_t kurz_window_color(const char *text) {
    static const struct { const char *name; int64_t color; } names[] = {
        {"black", 0}, {"white", 0xffffff}, {"red", 0xff0000}, {"green", 0x00a000}, {"blue", 0x0000ff}, {"yellow", 0xffff00}, {"orange", 0xff8800},
        {"purple", 0x8000c0}, {"pink", 0xff80c0}, {"brown", 0x805030}, {"gray", 0x808080}, {"cyan", 0x00c0c0}};
    if (*text == '#') {
        char *end;
        size_t length = strlen(text + 1);
        long number = strtol(text + 1, &end, 16);
        if (*end || number < 0 || text[1] == '+' || text[1] == '-') return -1;
        if (length == 6) return number;
        if (length == 3) return (number >> 8) * 0x110000 + (number >> 4 & 15) * 0x1100 + (number & 15) * 0x11;
        return -1;
    }
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        if (!strcmp(text, names[i].name)) return names[i].color;
    return -1;
}

static inline void put(int64_t x, int64_t y, int64_t color) {
    if (card_state == CARD_DRAWS) card_box(x, y, 1, 1, color);
    else if (x >= 0 && y >= 0 && x < width && y < height) pixels[y * width + x] = (uint32_t)color;
}

int64_t kurz_window_get(int64_t x, int64_t y) {
    if (is_on_card) card_read();
    return is_open && x >= 0 && y >= 0 && x < width && y < height ? (int64_t)(pixels[y * width + x] & 0xffffff) : -1;
}

void kurz_window_box(int64_t x, int64_t y, int64_t w, int64_t h, int64_t color) {
    if (!pixels) return;
    if (card_state == CARD_DRAWS) {
        card_box(x, y, w, h, color);
        return;
    }
    int64_t right = x + w > width ? width : x + w, bottom = y + h > height ? height : y + h;
    for (int64_t j = y < 0 ? 0 : y; j < bottom; j++)
        for (int64_t i = x < 0 ? 0 : x; i < right; i++) pixels[j * width + i] = (uint32_t)color;
}

void kurz_window_line(int64_t x1, int64_t y1, int64_t x2, int64_t y2, int64_t color) {
    if (!pixels) return;
    double dx = (double)(x2 - x1), dy = (double)(y2 - y1), steps = fmax(fmax(fabs(dx), fabs(dy)), 1);
    if (steps > 100000) return;
    for (double i = 0; i <= steps; i++) put(x1 + llround(dx * i / steps), y1 + llround(dy * i / steps), color);
}

void kurz_window_circle(int64_t x, int64_t y, int64_t radius, int64_t color) {
    if (!pixels) return;
    for (int64_t j = y - radius < 0 ? 0 : y - radius; j <= y + radius && j < height; j++) {
        if (card_state == CARD_DRAWS) {
            int64_t half = (int64_t)sqrt((double)(radius * radius + radius - (j - y) * (j - y)));
            card_box(x - half, j, half * 2 + 1, 1, color);
            continue;
        }
        for (int64_t i = x - radius < 0 ? 0 : x - radius; i <= x + radius && i < width; i++)
            if ((i - x) * (i - x) + (j - y) * (j - y) <= radius * radius + radius) put(i, j, color);
    }
}

/* The next letter of a text, and moves behind it */
static uint32_t next_letter(const unsigned char **at) {
    const unsigned char *c = *at;
    uint32_t code = *c++;
    int more = code >= 0xf0 ? 3 : code >= 0xe0 ? 2 : code >= 0xc0 ? 1 : 0;
    if (more) code &= 0x3fu >> more;
    while (more-- && (*c & 0xc0) == 0x80) code = code << 6 | (*c++ & 0x3f);
    *at = c;
    return code;
}

static const unsigned char *shape_of(uint32_t code) {
    if (code < 128) return (const unsigned char *)font8x8_basic[code];
    int low = 0, high = (int)(sizeof more_letters / sizeof *more_letters) - 1;
    while (low <= high) {
        int middle = (low + high) / 2;
        if (more_letters[middle].code == code) return more_letters[middle].shape;
        if (more_letters[middle].code < code) low = middle + 1;
        else high = middle - 1;
    }
    return (const unsigned char *)font8x8_basic['?'];
}

void kurz_window_write(int64_t x, int64_t y, const char *text, int64_t color, int64_t size) {
    if (!pixels) return;
    int64_t start = x;
    for (const unsigned char *c = (const unsigned char *)text; *c;) {
        uint32_t code = next_letter(&c);
        if (code == '\n') {
            x = start;
            y += 9 * size;
            continue;
        }
        const unsigned char *shape = shape_of(code);
        for (int row = 0; row < 8; row++)
            for (int column = 0, wide = 1; column < 8; column += wide) {       /* dots beside each other are one box */
                for (wide = 1; (shape[row] >> column & 1) && column + wide < 8 && (shape[row] >> (column + wide) & 1);) wide++;
                if (shape[row] >> column & 1) kurz_window_box(x + column * size, y + row * size, size * wide, size, color);
            }
        x += 8 * size;
    }
}

/* One pixel of a picture on what is there. Most are solid or see-through, and those need no mixing. (n + 1 + (n >> 8)) >> 8
   is n / 255 rounded down, for all n that can come here. */
static inline void mix(uint32_t *place, const uint8_t *a) {
    uint32_t solid = a[3], under = *place;
    if (!solid) return;
    if (solid == 255) {
        *place = (uint32_t)a[0] << 16 | (uint32_t)a[1] << 8 | a[2];
        return;
    }
    uint32_t red = a[0] * solid + (under >> 16 & 255) * (255 - solid) + 127, green = a[1] * solid + (under >> 8 & 255) * (255 - solid) + 127;
    uint32_t blue = a[2] * solid + (under & 255) * (255 - solid) + 127;
#define PART(n) (((n) + 1 + ((n) >> 8)) >> 8)
    *place = PART(red) << 16 | PART(green) << 8 | PART(blue);
#undef PART
}

/* The same for 4 pixels at once, with steps that every processor has */
typedef uint8_t Bytes __attribute__((vector_size(16)));
typedef uint16_t Halves __attribute__((vector_size(16)));
typedef uint32_t Four __attribute__((vector_size(16)));
static inline Halves mix_two(Halves a, Halves under) {
    Halves solid = __builtin_shufflevector(a, a, 3, 3, 3, 3, 7, 7, 7, 7);
    Halves sum = a * solid + under * (255 - solid) + 127;
    return (sum + 1 + (sum >> 8)) >> 8;
}
static inline void mix_four(uint32_t *place, const uint8_t *from) {
    const Bytes nothing = {0};
    Four a, under;
    memcpy(&a, from, 16);
    memcpy(&under, place, 16);
    Four untouched = (Four)(a >> 24 == 0);
    a = (a & 0xff00ff00) | (a & 0xff) << 16 | (a >> 16 & 0xff);          /* blue first, as in the window */
#define LOW(x) (Halves)__builtin_shufflevector((Bytes)(x), nothing, 0, 16, 1, 17, 2, 18, 3, 19, 4, 20, 5, 21, 6, 22, 7, 23)
#define HIGH(x) (Halves)__builtin_shufflevector((Bytes)(x), nothing, 8, 24, 9, 25, 10, 26, 11, 27, 12, 28, 13, 29, 14, 30, 15, 31)
    Halves low = mix_two(LOW(a), LOW(under)), high = mix_two(HIGH(a), HIGH(under));
#undef LOW
#undef HIGH
    Four mixed = (Four)__builtin_shufflevector((Bytes)low, (Bytes)high, 0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30);
    /* The highest byte is 0 where something was drawn, and stays as it was where the picture is see-through */
    mixed = (mixed & 0xffffff) | (under & 0xff000000 & untouched);
    memcpy(place, &mixed, 16);
}

/* count pixels beside each other. 8 at a time, which are often all solid, or all see-through. */
static void mix_line(uint32_t *place, const uint8_t *from, int64_t count) {
    const uint32_t one = 1;
    int64_t x = 0;
    if (*(const uint8_t *)&one == 1)
        for (; x + 8 <= count; x += 8) {
            uint32_t part[8], all = 0xff000000, any = 0;
            memcpy(part, from + x * 4, 32);
            for (int i = 0; i < 8; i++) all &= part[i], any |= part[i];
            if (all >= 0xff000000)
                for (int i = 0; i < 8; i++) place[x + i] = (part[i] & 0xff) << 16 | (part[i] & 0xff00) | (part[i] >> 16 & 0xff);
            else if (any >> 24) mix_four(place + x, from + x * 4), mix_four(place + x + 4, from + x * 4 + 16), work += 16;
        }
    for (; x < count; x++) mix(place + x, from + x * 4);
}

/* A picture of 4 bytes for each pixel: red, green, blue and how solid it is */
void kurz_window_pixels(const uint8_t *from, int64_t w, int64_t h, int64_t left, int64_t top, int64_t size) {
    if (!pixels || size > 100000 || left > width || top > height || left < -w * size || top < -h * size) return;
    int64_t first = left < 0 ? -left : 0, last = left + w * size > width ? width - left : w * size;    /* inside the picture */
    int64_t made = -1;                                     /* the row that is enlarged in wide_line */
    if (first >= last) return;
    int64_t above = top < 0 ? 0 : top, below = top + h * size > height ? height : top + h * size;
    if (below <= above) return;
    if (card_state == CARD_DRAWS) {
        card_picture(from, w, h, left, top, size);
        return;
    }
    work += (last - first) * (below - above);
    for (int64_t y = top < 0 ? 0 : top; y < top + h * size && y < height; y++) {
        const uint8_t *row = from + (y - top) / size * w * 4;
        if (size == 1) {
            mix_line(pixels + y * width + left + first, row + first * 4, last - first);
            continue;
        }
        if (made != (y - top) / size) {
            made = (y - top) / size;
            for (int64_t x = first; x < last;) {
                uint32_t dot;
                memcpy(&dot, row + x / size * 4, 4);
                int64_t end = (x / size + 1) * size;
                if (end > last) end = last;
                for (; x < end; x++) wide_line[x - first] = dot;
            }
        }
        mix_line(pixels + y * width + left + first, (const uint8_t *)wide_line, last - first);
    }
}

/* For other packages: the picture, and how many windows were opened, as a system can give a new one the name of an old */
int kurz_window_count(void) { return open_count; }
uint32_t *kurz_window_picture(int *w, int *h, int *times, bool *in_test) {
    if (is_on_card) {                                     /* the package space takes the card itself */
        card_read();
        card_close();
        is_on_card = false;
        card_failed = true;
    }
    *w = width, *h = height, *times = scale, *in_test = is_test;
    return is_open ? pixels : NULL;
}
void kurz_window_show_with(bool (*show)(void)) { show_with = show; }

/* For tests: 1 draws with the graphics card, -1 never does, and 0 is as usual. Whether the card draws now */
bool kurz_window_card(int64_t wish) {
    card_wish = (int)wish;
    if (wish < 0 && is_on_card) card_read();
    if (wish > 0 && is_open && !is_test && !is_on_card) count_work();
    return card_state == CARD_DRAWS;
}
