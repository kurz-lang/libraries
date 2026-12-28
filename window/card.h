/* Drawing with the graphics card, through OpenGL 2 with frame buffers. A window starts without it, as its driver takes
   memory and time to start; heavy scenes change to it by themselves, see count_work. The picture is then on the card, in
   the size of the window without its scale. Without a card that can do this, and on a Mac, the processor draws. */
enum { CARD_OFF, CARD_DRAWS, CARD_SHOWS };  /* SHOWS: the processor draws again, as something reads the pixels, and the card only shows them */
static int card_state;
static int64_t card_sent;                   /* how many pixels of new pictures went to the card for this picture */
static int card_wish;                       /* for tests: 1 is always, even if it is not a real card, and -1 is never */

#if defined(__APPLE__) || defined(__wasm__)
static bool card_start(void) { return false; }
static void card_box(int64_t x, int64_t y, int64_t w, int64_t h, int64_t color) { (void)x, (void)y, (void)w, (void)h, (void)color; }
static void card_picture(const uint8_t *from, int64_t w, int64_t h, int64_t x, int64_t y, int64_t size) { (void)from, (void)w, (void)h, (void)x, (void)y, (void)size; }
static void card_read(void) {}
static void card_show(void) {}
static void card_close(void) {}
#else
#include <stddef.h>
#ifdef _WIN32
#define GL_CALL __stdcall
#else
#include <dlfcn.h>
#define GL_CALL
#endif

enum {
    GL_QUADS = 7, GL_BLEND = 0xbe2, GL_SRC_ALPHA = 0x302, GL_ONE_MINUS_SRC_ALPHA = 0x303, GL_UNPACK_ALIGNMENT = 0xcf5, GL_MAX_TEXTURE_SIZE = 0xd33, GL_TEXTURE_2D = 0xde1,
    GL_UNSIGNED_BYTE = 0x1401, GL_FLOAT = 0x1406, GL_RGBA = 0x1908, GL_RENDERER = 0x1f01, GL_NEAREST = 0x2600, GL_TEXTURE_MAG = 0x2800, GL_TEXTURE_MIN = 0x2801, GL_WRAP_S = 0x2802,
    GL_WRAP_T = 0x2803, GL_RGBA8 = 0x8058, GL_BGRA = 0x80e1, GL_CLAMP_TO_EDGE = 0x812f, GL_ARRAY_BUFFER = 0x8892, GL_STREAM_DRAW = 0x88e0, GL_FRAGMENT_SHADER = 0x8b30,
    GL_VERTEX_SHADER = 0x8b31, GL_LINK_STATUS = 0x8b82, GL_FRAMEBUFFER = 0x8d40, GL_COLOR_ATTACHMENT0 = 0x8ce0, GL_FRAMEBUFFER_COMPLETE = 0x8cd5
};
#define GL_FUNCTIONS \
    F(void, Viewport, (int, int, int, int)) F(void, Enable, (unsigned)) F(void, Disable, (unsigned)) F(void, BlendFunc, (unsigned, unsigned)) F(void, GetIntegerv, (unsigned, int *)) \
    F(const unsigned char *, GetString, (unsigned)) F(void, GenTextures, (int, unsigned *)) F(void, BindTexture, (unsigned, unsigned)) F(void, TexParameteri, (unsigned, unsigned, int)) \
    F(void, TexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) F(void, TexSubImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) \
    F(void, DrawArrays, (unsigned, int, int)) F(void, PixelStorei, (unsigned, int)) F(void, ReadPixels, (int, int, int, int, unsigned, unsigned, void *)) F(unsigned, GetError, (void)) \
    F(unsigned, CreateShader, (unsigned)) F(void, ShaderSource, (unsigned, int, const char *const *, const int *)) F(void, CompileShader, (unsigned)) F(unsigned, CreateProgram, (void)) \
    F(void, AttachShader, (unsigned, unsigned)) F(void, BindAttribLocation, (unsigned, unsigned, const char *)) F(void, LinkProgram, (unsigned)) \
    F(void, GetProgramiv, (unsigned, unsigned, int *)) F(void, UseProgram, (unsigned)) F(void, GenBuffers, (int, unsigned *)) F(void, BindBuffer, (unsigned, unsigned)) \
    F(void, BufferData, (unsigned, ptrdiff_t, const void *, unsigned)) F(void, EnableVertexAttribArray, (unsigned)) \
    F(void, VertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *)) F(void, GenFramebuffers, (int, unsigned *)) F(void, BindFramebuffer, (unsigned, unsigned)) \
    F(void, FramebufferTexture2D, (unsigned, unsigned, unsigned, unsigned, int)) F(unsigned, CheckFramebufferStatus, (unsigned))
#define F(result, name, inputs) static result (GL_CALL *gl##name) inputs;
GL_FUNCTIONS
#undef F
/* Not in every OpenGL 2: marks that tell when the card has come to them */
static void *(GL_CALL *glFenceSync)(unsigned, unsigned);
static unsigned (GL_CALL *glClientWaitSync)(void *, unsigned, uint64_t);
static void (GL_CALL *glDeleteSync)(void *);

#ifdef _WIN32
static HDC card_place;
static HGLRC card_context;
static HMODULE card_library;

static void *card_function(const char *name) {
    static void *(WINAPI *find)(const char *);
    if (!find) find = (void *(WINAPI *)(const char *))(void *)GetProcAddress(card_library, "wglGetProcAddress");
    void *found = find(name);
    if (!found || (uintptr_t)found <= 3 || found == (void *)(intptr_t)-1) found = (void *)GetProcAddress(card_library, name);
    return found;
}

static bool open_card(void) {
    if (!card_library) card_library = LoadLibraryExA("opengl32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!card_library) return false;
    HGLRC (WINAPI *create)(HDC) = (HGLRC (WINAPI *)(HDC))(void *)GetProcAddress(card_library, "wglCreateContext");
    BOOL (WINAPI *make)(HDC, HGLRC) = (BOOL (WINAPI *)(HDC, HGLRC))(void *)GetProcAddress(card_library, "wglMakeCurrent");
    if (!create || !make) return false;
    card_place = GetDC(window);
    PIXELFORMATDESCRIPTOR wish = {0};       /* the same as in the package space, as a window can only have one */
    wish.nSize = sizeof wish;
    wish.nVersion = 1;
    wish.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    wish.cColorBits = 24;
    wish.cDepthBits = 24;
    int kind = ChoosePixelFormat(card_place, &wish);
    return kind && SetPixelFormat(card_place, kind, &wish) && (card_context = create(card_place)) && make(card_place, card_context);
}

static void drop_card(void) {
    BOOL (WINAPI *make)(HDC, HGLRC) = (BOOL (WINAPI *)(HDC, HGLRC))(void *)GetProcAddress(card_library, "wglMakeCurrent");
    BOOL (WINAPI *drop)(HGLRC) = (BOOL (WINAPI *)(HGLRC))(void *)GetProcAddress(card_library, "wglDeleteContext");
    make(NULL, NULL);
    if (card_context) drop(card_context);
    card_context = NULL;
    ReleaseDC(window, card_place);
}
static void swap_card(void) { SwapBuffers(card_place); }
static void never_wait(void) {
    BOOL (WINAPI *swap_each)(int) = (BOOL (WINAPI *)(int))card_function("wglSwapIntervalEXT");
    if (swap_each) swap_each(0);
}
#else
static void *card_library, *card_context;
static void (*card_swap)(void *, unsigned long);
static void *card_function(const char *name) {
    void *(*find)(const char *) = (void *(*)(const char *))dlsym(card_library, "glXGetProcAddressARB");
    return find ? find(name) : NULL;
}

static bool open_card(void) {
    if (!card_library) card_library = dlopen("libGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (!card_library) return false;
    void *(*create)(void *, void *, void *, int) = (void *(*)(void *, void *, void *, int))dlsym(card_library, "glXCreateContext");
    int (*make)(void *, unsigned long, void *) = (int (*)(void *, unsigned long, void *))dlsym(card_library, "glXMakeCurrent");
    int (*config)(void *, void *, int, int *) = (int (*)(void *, void *, int, int *))dlsym(card_library, "glXGetConfig");
    int (*is_there)(void *, int *, int *) = (int (*)(void *, int *, int *))dlsym(card_library, "glXQueryExtension");
    card_swap = (void (*)(void *, unsigned long))dlsym(card_library, "glXSwapBuffers");
    if (!create || !make || !config || !is_there || !card_swap || !is_there(display, NULL, NULL)) return false;
    XVisualInfo wish = {0}, *found;
    int count = 0, can = 0, two = 0;
    wish.visualid = XVisualIDFromVisual(DefaultVisual(display, DefaultScreen(display)));
    found = XGetVisualInfo(display, VisualIDMask, &wish, &count);
    if (!found) return false;
    config(display, found, 1, &can);
    config(display, found, 5, &two);
    card_context = can && two ? create(display, found, NULL, 1) : NULL;
    XFree(found);
    return card_context && make(display, window, card_context);
}

static void drop_card(void) {
    if (!card_library) return;
    int (*make)(void *, unsigned long, void *) = (int (*)(void *, unsigned long, void *))dlsym(card_library, "glXMakeCurrent");
    void (*drop)(void *, void *) = (void (*)(void *, void *))dlsym(card_library, "glXDestroyContext");
    if (!card_context || !make || !drop) return;
    make(display, 0, NULL);
    drop(display, card_context);
    card_context = NULL;
}
static void swap_card(void) { card_swap(display, window); }
static void never_wait(void) {
    int (*swap_each)(int) = (int (*)(int))card_function("glXSwapIntervalMESA");
    if (swap_each) swap_each(0);
}
#endif

typedef struct { float x, y, u, v; uint8_t color[4]; } Corner;
typedef struct { uint64_t key; int16_t x, y; } Known;       /* a picture on the large one; key 0 is an empty place */
typedef struct { uint64_t key; unsigned name; int64_t used; } Large;
enum { MOST_CORNERS = 16384, SHARED = 2048, MOST_KNOWN = 8192, MOST_LARGE = 12, LARGE = 512 };
static struct {
    unsigned program, buffer, target, picture, shared, bound;   /* target draws into picture; shared holds all smaller pictures */
    Corner *corners;
    int count;
    Known known[MOST_KNOWN];
    int known_count, x, y, row_height;                      /* where the next one goes on the shared one */
    Large large[MOST_LARGE];
    int64_t time;
    void *marks[2];                                         /* the ends of the last two pictures */
} card;

static unsigned new_texture(int w, int h, const void *from, unsigned order) {
    unsigned name = 0;
    glGenTextures(1, &name);
    glBindTexture(GL_TEXTURE_2D, name);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, order, GL_UNSIGNED_BYTE, from);
    return name;
}

static void draw_corners(void) {
    if (!card.count) return;
    glBindTexture(GL_TEXTURE_2D, card.bound);
    glBufferData(GL_ARRAY_BUFFER, card.count * (ptrdiff_t)sizeof(Corner), card.corners, GL_STREAM_DRAW);
    glDrawArrays(GL_QUADS, 0, card.count);
    card.count = 0;
}

static void add_quad(unsigned texture, float x, float y, float w, float h, float u, float v, float u2, float v2, uint32_t color) {
    if (card.count + 4 > MOST_CORNERS || card.bound != texture) draw_corners();
    card.bound = texture;
    float left = x * 2 / (float)width - 1, right = (x + w) * 2 / (float)width - 1, up = y * 2 / (float)height - 1, down = (y + h) * 2 / (float)height - 1;
    Corner *to = card.corners + card.count, all[4] = {{left, up, u, v, {0}}, {right, up, u2, v, {0}}, {right, down, u2, v2, {0}}, {left, down, u, v2, {0}}};
    for (int i = 0; i < 4; i++) all[i].color[0] = (uint8_t)(color >> 16), all[i].color[1] = (uint8_t)(color >> 8), all[i].color[2] = (uint8_t)color, all[i].color[3] = 255;
    memcpy(to, all, sizeof all);
    card.count += 4;
}

/* Forgets the smaller pictures, when there is no room for more. Its first pixel is white, for boxes. */
static void empty_shared(void) {
    draw_corners();
    memset(card.known, 0, sizeof card.known);
    card.known_count = 0;
    card.x = 1, card.y = 0, card.row_height = 1;
    const uint32_t white = 0xffffffff;
    glBindTexture(GL_TEXTURE_2D, card.shared);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &white);
}

static void card_box(int64_t x, int64_t y, int64_t w, int64_t h, int64_t color) {
    int64_t right = x + w > width ? width : x + w, bottom = y + h > height ? height : y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= right || y >= bottom) return;
    /* What is under a box that covers all need not be drawn */
    if (x == 0 && y == 0 && right == width && bottom == height) card.count = 0;
    const float middle = 0.5f / SHARED;
    add_quad(card.shared, (float)x, (float)y, (float)(right - x), (float)(bottom - y), middle, middle, middle, middle, (uint32_t)color);
}

/* A program can change a picture, or make a new one at the same place in memory, so what is in it counts */
static uint64_t key_of(const uint8_t *from, int64_t w, int64_t h) {
    uint64_t part[4] = {1, 2, 3, 4}, result = (uint64_t)w << 32 ^ (uint64_t)h;
    size_t size = (size_t)(w * h) * 4, i = 0;
    for (; i + 32 <= size; i += 32) {
        uint64_t next[4];
        memcpy(next, from + i, 32);
        for (int j = 0; j < 4; j++) part[j] = (part[j] ^ next[j]) * 0x9E3779B97F4A7C15u, part[j] ^= part[j] >> 32;
    }
    for (; i < size; i += 4) {
        uint32_t next;
        memcpy(&next, from + i, 4);
        part[i / 4 % 4] = (part[i / 4 % 4] ^ next) * 0x9E3779B97F4A7C15u;
    }
    for (int j = 0; j < 4; j++) result = (result ^ part[j]) * 0xD6E8FEB86659FD93u, result ^= result >> 32;
    return result ? result : 1;
}

static void card_picture(const uint8_t *from, int64_t w, int64_t h, int64_t x, int64_t y, int64_t size) {
    if (w < 1 || h < 1) return;
    uint64_t key = key_of(from, w, h);
    if (w > LARGE || h > LARGE) {
        Large *place = NULL;
        for (int i = 0; i < MOST_LARGE && !place; i++) if (card.large[i].key == key) place = &card.large[i];
        if (!place) {
            place = card.large;
            for (int i = 1; i < MOST_LARGE; i++) if (card.large[i].used < place->used) place = &card.large[i];
            draw_corners();                                 /* they may need the old one */
            card_sent += w * h;
            if (!place->name) place->name = new_texture((int)w, (int)h, from, GL_RGBA);
            else {
                glBindTexture(GL_TEXTURE_2D, place->name);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (int)w, (int)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, from);
            }
            place->key = key;
        }
        place->used = ++card.time;
        add_quad(place->name, (float)x, (float)y, (float)(w * size), (float)(h * size), 0, 0, 1, 1, 0xffffff);
        return;
    }
    Known *place = &card.known[key % MOST_KNOWN];
    while (place->key && place->key != key) place = place + 1 == card.known + MOST_KNOWN ? card.known : place + 1;
    if (!place->key) {
        if (card.x + w > SHARED) card.x = 0, card.y += card.row_height, card.row_height = 0;
        if (card.y + h > SHARED || card.known_count > MOST_KNOWN / 2) {
            empty_shared();
            place = &card.known[key % MOST_KNOWN];
            if (card.x + w > SHARED) card.x = 0, card.y = card.row_height;
        }
        glBindTexture(GL_TEXTURE_2D, card.shared);
        glTexSubImage2D(GL_TEXTURE_2D, 0, card.x, card.y, (int)w, (int)h, GL_RGBA, GL_UNSIGNED_BYTE, from);
        *place = (Known){key, (int16_t)card.x, (int16_t)card.y};
        card.known_count++;
        card_sent += w * h;
        card.x += (int)w;
        if (h > card.row_height) card.row_height = (int)h;
    }
    float u = (float)place->x / SHARED, v = (float)place->y / SHARED;
    add_quad(card.shared, (float)x, (float)y, (float)(w * size), (float)(h * size), u, v, u + (float)w / SHARED, v + (float)h / SHARED, 0xffffff);
}

/* Something reads the pixels: takes the picture back, and from now on the processor draws in this window */
static void card_read(void) {
    if (card_state != CARD_DRAWS) return;
    draw_corners();
    glReadPixels(0, 0, width, height, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
    for (int i = 0; i < width * height; i++) pixels[i] &= 0xffffff;
    card_state = CARD_SHOWS;
}

static void card_show(void) {
    draw_corners();
    glDisable(GL_BLEND);
    if (card_state == CARD_SHOWS) {
        glBindTexture(GL_TEXTURE_2D, card.picture);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width * scale, height * scale);
    add_quad(card.picture, 0, 0, (float)width, (float)height, 0, 1, 1, 0, 0xffffff);
    draw_corners();
    swap_card();
    /* When the card is slower than the game, only two pictures wait for it: with more, keys would seem slow */
    if (glFenceSync && glClientWaitSync && glDeleteSync) {
        if (card.marks[0]) {
            glClientWaitSync(card.marks[0], 1, 1000000000);
            glDeleteSync(card.marks[0]);
        }
        card.marks[0] = card.marks[1];
        card.marks[1] = glFenceSync(0x9117, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, card.target);
    glViewport(0, 0, width, height);
    glEnable(GL_BLEND);
}

static void card_close(void) {
    if (card_state == CARD_OFF) return;
    drop_card();                                            /* with all that is on it */
    free(card.corners);
    card.corners = NULL;
    card_state = CARD_OFF;
}

static bool make_card(void) {
    if (!open_card()) return false;
#define F(result, name, inputs) if (!(*(void **)&gl##name = card_function("gl" #name))) return false;
    GL_FUNCTIONS
#undef F
    /* On Linux, functions that the driver does not have can be found too, so what it says counts */
    const char *version = (const char *)glGetString(0x1f02), *more = (const char *)glGetString(0x1f03);
    double number = version ? atof(version) : 0;
    if (number < 3 && !(more && strstr(more, "GL_ARB_framebuffer_object"))) return false;
    bool has_marks = number > 3.15 || (more && strstr(more, "GL_ARB_sync"));
    *(void **)&glFenceSync = has_marks ? card_function("glFenceSync") : NULL;
    *(void **)&glClientWaitSync = has_marks ? card_function("glClientWaitSync") : NULL;
    *(void **)&glDeleteSync = has_marks ? card_function("glDeleteSync") : NULL;
    /* Some computers only act as if there were a card, which is slower than drawing here */
    const char *name = (const char *)glGetString(GL_RENDERER);
    if (card_wish != 1 && (!name || strstr(name, "llvmpipe") || strstr(name, "softpipe") || strstr(name, "SwiftShader") || strstr(name, "GDI Generic"))) return false;
    int most = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &most);
    if (most < SHARED || most < width || most < height) return false;
    unsigned parts[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    const char *code[2] = {
        "#version 110\n"
        "attribute vec4 place; attribute vec4 color; varying vec2 at; varying vec4 paint;\n"
        "void main() { gl_Position = vec4(place.xy, 0.0, 1.0); at = place.zw; paint = color; }\n",
        "#version 110\n"
        "uniform sampler2D picture; varying vec2 at; varying vec4 paint;\n"
        "void main() { gl_FragColor = texture2D(picture, at) * paint; }\n"};
    memset(&card, 0, sizeof card);
    card.program = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        glShaderSource(parts[i], 1, &code[i], NULL);
        glCompileShader(parts[i]);
        glAttachShader(card.program, parts[i]);
    }
    glBindAttribLocation(card.program, 0, "place");
    glBindAttribLocation(card.program, 1, "color");
    glLinkProgram(card.program);
    int is_fine = 0;
    glGetProgramiv(card.program, GL_LINK_STATUS, &is_fine);
    if (!is_fine) return false;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    card.shared = new_texture(SHARED, SHARED, NULL, GL_RGBA);
    card.picture = new_texture(width, height, pixels, GL_BGRA);    /* goes on with what is there */
    glGenFramebuffers(1, &card.target);
    glBindFramebuffer(GL_FRAMEBUFFER, card.target);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, card.picture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
    glViewport(0, 0, width, height);
    glUseProgram(card.program);
    glGenBuffers(1, &card.buffer);
    glBindBuffer(GL_ARRAY_BUFFER, card.buffer);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 4, GL_FLOAT, 0, sizeof(Corner), NULL);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, 1, sizeof(Corner), (void *)offsetof(Corner, color));
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    never_wait();                                           /* the window waits already */
    card.corners = malloc(MOST_CORNERS * sizeof(Corner));
    if (!card.corners) return false;
    empty_shared();
    return glGetError() == 0;
}

static bool card_start(void) {
    if (card_state != CARD_OFF) return card_state == CARD_DRAWS;
    if (make_card()) card_state = CARD_DRAWS;
    else {
        drop_card();
        free(card.corners);
        card.corners = NULL;
    }
    return card_state == CARD_DRAWS;
}
#endif
