/* The C side of the sound package: plays files, tones and samples with miniaudio, which is in miniaudio.h. */
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#ifdef __wasm__                    /* in a browser, there are no threads, and the page has the speaker */
#define MA_NO_THREADING
#define MA_NO_DEVICE_IO
#endif
#include "miniaudio.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

typedef struct Playing {
    ma_sound sound;
    ma_waveform wave;
    bool is_tone;
    int64_t number;
    struct Playing *next;
} Playing;

static ma_engine engine;
#ifdef __wasm__
static ma_resource_manager web_files;
#endif
static bool is_open, is_test;
static Playing *all;
static int64_t last_number;

/* Samples that the program makes itself: they wait here until the speaker needs them */
static struct {
    ma_data_source_base base;
    ma_spinlock lock;
    float *items;
    size_t start, end, room;
    ma_uint32 rate, channels;
    ma_sound sound;
    bool is_open;
} queue;

static const char *open_engine(void) {
    if (is_open) return "";
    ma_engine_config config = ma_engine_config_init();
    if (is_test) {
        config.noDevice = MA_TRUE;
        config.channels = 1;
        config.sampleRate = 44100;
    }
#ifdef __wasm__
    if (!is_test) {
        config.noDevice = MA_TRUE;
        config.channels = 2;
        config.sampleRate = 48000;
    }
    static bool has_files;
    if (!has_files) {
        ma_resource_manager_config files = ma_resource_manager_config_init();
        files.jobThreadCount = 0;
        files.flags = MA_RESOURCE_MANAGER_FLAG_NO_THREADING;
        files.decodedFormat = ma_format_f32;
        files.decodedSampleRate = config.sampleRate;
        if (ma_resource_manager_init(&files, &web_files) != MA_SUCCESS) return "there is not enough memory";
        has_files = true;
    }
    config.pResourceManager = &web_files;
#endif
    ma_result result = ma_engine_init(&config, &engine);
    if (result != MA_SUCCESS) return ma_result_description(result);
    is_open = true;
    return "";
}

static void forget(Playing *playing) {
    ma_sound_uninit(&playing->sound);
    if (playing->is_tone) ma_waveform_uninit(&playing->wave);
    free(playing);
}

/* Room for one more sound. Those that have ended are forgotten. */
static Playing *new_playing(void) {
    for (Playing **place = &all; *place;) {
        Playing *playing = *place;
        if (ma_sound_is_playing(&playing->sound)) place = &playing->next;
        else {
            *place = playing->next;
            forget(playing);
        }
    }
    return calloc(1, sizeof(Playing));
}

static void begin(Playing *playing, double volume) {
    playing->number = ++last_number;
    playing->next = all;
    all = playing;
    ma_sound_set_volume(&playing->sound, (float)volume);
    ma_sound_start(&playing->sound);
}

static Playing *numbered(int64_t number) {
    for (Playing *playing = all; playing; playing = playing->next)
        if (playing->number == number) return playing;
    return NULL;
}

int64_t kurz_sound_last(void) { return last_number; }

static long size_of(const char *path) {
#ifdef _WIN32
    wchar_t wide[4096];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 4096)) return 0;
    FILE *file = _wfopen(wide, L"rb");
#else
    FILE *file = fopen(path, "rb");
#endif
    if (!file) return 0;
    long size = fseek(file, 0, SEEK_END) ? 0 : ftell(file);
    fclose(file);
    return size;
}

/* "" if it worked, otherwise why not. A long file is read while it plays; a short one is kept, to play it again at once. */
const char *kurz_sound_file(const char *path, bool repeats, double volume) {
    const char *problem = open_engine();
    if (*problem) return problem;
#ifdef __wasm__
    bool is_long = false;              /* reading while it plays needs a thread */
    (void)size_of;
#else
    bool is_long = size_of(path) > 1000000;
#endif
    Playing *playing = new_playing();
    if (!playing) return "there is not enough memory";
    ma_uint32 flags = MA_SOUND_FLAG_NO_SPATIALIZATION | (is_long ? MA_SOUND_FLAG_STREAM : MA_SOUND_FLAG_DECODE);
    ma_resource_manager *files = ma_engine_get_resource_manager(&engine);
#ifdef _WIN32
    wchar_t wide[4096];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 4096)) {
        free(playing);
        return "its name is too long";
    }
    if (!is_long) ma_resource_manager_register_file_w(files, wide, MA_RESOURCE_MANAGER_DATA_SOURCE_FLAG_DECODE);
    ma_result result = ma_sound_init_from_file_w(&engine, wide, flags, NULL, NULL, &playing->sound);
#else
    if (!is_long) ma_resource_manager_register_file(files, path, MA_RESOURCE_MANAGER_DATA_SOURCE_FLAG_DECODE);
    ma_result result = ma_sound_init_from_file(&engine, path, flags, NULL, NULL, &playing->sound);
#endif
    if (result != MA_SUCCESS) {
        free(playing);
        return result == MA_NO_BACKEND || result == MA_INVALID_FILE ? "it is not a wav, mp3 or flac file" : ma_result_description(result);
    }
    ma_sound_set_looping(&playing->sound, repeats);
    begin(playing, volume);
    return "";
}

/* shape: 0 sine, 1 square, 2 triangle, 3 saw */
const char *kurz_sound_tone(double pitch, double seconds, double volume, int64_t shape) {
    const char *problem = open_engine();
    if (*problem) return problem;
    Playing *playing = new_playing();
    if (!playing) return "there is not enough memory";
    ma_uint32 rate = ma_engine_get_sample_rate(&engine);
    ma_waveform_config config = ma_waveform_config_init(ma_format_f32, 1, rate, (ma_waveform_type)shape, 0.5, pitch);
    ma_waveform_init(&config, &playing->wave);
    ma_result result = ma_sound_init_from_data_source(&engine, &playing->wave, MA_SOUND_FLAG_NO_SPATIALIZATION, NULL, &playing->sound);
    if (result != MA_SUCCESS) {
        free(playing);
        return ma_result_description(result);
    }
    playing->is_tone = true;
    /* it ends in a few milliseconds instead of at once, which would click */
    ma_uint64 length = (ma_uint64)(seconds * rate), fade = rate / 200;
    if (fade > length / 2) fade = length / 2;
    ma_uint64 now = ma_engine_get_time_in_pcm_frames(&engine);
    begin(playing, volume);
    ma_sound_set_stop_time_with_fade_in_pcm_frames(&playing->sound, now + length, fade);
    return "";
}

void kurz_sound_stop(int64_t number) {
    Playing *playing = numbered(number);
    if (playing) ma_sound_stop(&playing->sound);
}

void kurz_sound_volume(int64_t number, double volume) {
    Playing *playing = numbered(number);
    if (playing) ma_sound_set_volume(&playing->sound, (float)volume);
}

bool kurz_sound_is_playing(int64_t number) {
    Playing *playing = numbered(number);
    return playing && ma_sound_is_playing(&playing->sound);
}

static ma_result queue_read(ma_data_source *source, void *out, ma_uint64 count, ma_uint64 *read) {
    (void)source;
    float *items = out;
    size_t wanted = (size_t)count * queue.channels;
    ma_spinlock_lock(&queue.lock);
    size_t there = queue.end - queue.start;
    if (there > wanted) there = wanted;
    if (there) memcpy(items, queue.items + queue.start, there * sizeof(float));
    queue.start += there;
    ma_spinlock_unlock(&queue.lock);
    memset(items + there, 0, (wanted - there) * sizeof(float));    /* silence until the program gives more */
    *read = count;
    return MA_SUCCESS;
}

static ma_result queue_format(ma_data_source *source, ma_format *format, ma_uint32 *channels, ma_uint32 *rate, ma_channel *map, size_t room) {
    (void)source;
    if (format) *format = ma_format_f32;
    if (channels) *channels = queue.channels;
    if (rate) *rate = queue.rate;
    if (map) ma_channel_map_init_standard(ma_standard_channel_map_default, map, room, queue.channels);
    return MA_SUCCESS;
}

static ma_data_source_vtable queue_table = {queue_read, NULL, queue_format, NULL, NULL, NULL, 0};

/* Adds samples from -1 to 1 after those that still wait */
const char *kurz_sound_samples(const double *samples, int64_t count, int64_t rate, int64_t channels) {
    const char *problem = open_engine();
    if (*problem) return problem;
    if (queue.is_open && (queue.rate != rate || queue.channels != channels)) {
        ma_sound_uninit(&queue.sound);
        ma_data_source_uninit(&queue.base);
        queue.is_open = false;
        queue.start = queue.end = 0;
    }
    ma_spinlock_lock(&queue.lock);
    size_t left = queue.end - queue.start;
    if (queue.end + (size_t)count > queue.room) {
        size_t room = (left + (size_t)count) * 2;
        float *items = room > queue.room ? malloc(room * sizeof(float)) : queue.items;
        if (!items) {
            ma_spinlock_unlock(&queue.lock);
            return "there is not enough memory";
        }
        if (left) memmove(items, queue.items + queue.start, left * sizeof(float));
        if (items != queue.items) {
            free(queue.items);
            queue.items = items;
            queue.room = room;
        }
        queue.start = 0;
        queue.end = left;
    }
    for (int64_t i = 0; i < count; i++) queue.items[queue.end + (size_t)i] = (float)samples[i];
    queue.end += (size_t)count;
    ma_spinlock_unlock(&queue.lock);
    if (!queue.is_open) {
        queue.rate = (ma_uint32)rate;
        queue.channels = (ma_uint32)channels;
        ma_data_source_config config = ma_data_source_config_init();
        config.vtable = &queue_table;
        ma_result result = ma_data_source_init(&config, &queue.base);
        if (result == MA_SUCCESS) result = ma_sound_init_from_data_source(&engine, &queue.base, MA_SOUND_FLAG_NO_SPATIALIZATION, NULL, &queue.sound);
        if (result != MA_SUCCESS) return ma_result_description(result);
        queue.is_open = true;
        ma_sound_start(&queue.sound);
    }
    return "";
}

double kurz_sound_waiting(void) {
    if (!queue.is_open) return 0;
    ma_spinlock_lock(&queue.lock);
    size_t left = queue.end - queue.start;
    ma_spinlock_unlock(&queue.lock);
    return (double)left / queue.channels / queue.rate;
}

/* Whether something that ends by itself is still to be heard */
bool kurz_sound_is_busy(void) {
    for (Playing *playing = all; playing; playing = playing->next)
        if (ma_sound_is_playing(&playing->sound) && !ma_sound_is_looping(&playing->sound)) return true;
    return kurz_sound_waiting() > 0;
}

void kurz_sound_test(void) {
    if (is_open) {
        while (all) {
            Playing *next = all->next;
            forget(all);
            all = next;
        }
        if (queue.is_open) ma_sound_uninit(&queue.sound);
        queue.is_open = false;
        queue.start = queue.end = 0;
        ma_engine_uninit(&engine);
        is_open = false;
    }
    is_test = true;
}

/* What the next moment sounds like, in a test */
bool kurz_sound_heard(double *samples, int64_t count) {
    if (!is_test || *open_engine()) return false;
    float part[512];
    for (int64_t done = 0; done < count;) {
        ma_uint64 size = count - done < 512 ? (ma_uint64)(count - done) : 512, got = 0;
        memset(part, 0, sizeof part);
        ma_engine_read_pcm_frames(&engine, part, size, &got);
        for (ma_uint64 i = 0; i < size; i++) samples[done + (int64_t)i] = part[i];
        done += (int64_t)size;
    }
    return true;
}

#ifdef __wasm__
/* web.js of Kurz asks for the next moment of sound, whenever the program waits: 48000 pairs of left and right a second.
   NULL when the program has not played anything. */
__attribute__((export_name("kurz_sound_next"))) float *kurz_sound_next(int count) {
    static float part[1024];
    ma_uint64 got = 0;
    if (!is_open || is_test || count > 512) return NULL;
    memset(part, 0, sizeof part);
    ma_engine_read_pcm_frames(&engine, part, (ma_uint64)count, &got);
    return part;
}
#endif
