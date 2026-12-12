/* Drive the retail ROM with standard GBA key masks and inspect the video/SRAM. */
#include <mgba/flags.h>
#include <mgba/core/core.h>
#if __has_include(<mgba/core/blip_buf.h>)
#include <mgba/core/blip_buf.h>
#define HAVE_BLIP 1
#endif
#include <mgba/core/log.h>
#include <mgba/gba/core.h>
#include <mgba-util/vfs.h>

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { Width = 240, Height = 160, AudioRate = 48000 };
static color_t video[Width * Height];

static int write_pixels(FILE* file) {
    static uint8_t rgb[Width * Height * 3];
    uint8_t* out = rgb;
    for (size_t i = 0; i < Width * Height; ++i) {
        const color_t pixel = video[i];
#ifdef COLOR_16_BIT
#ifdef COLOR_5_6_5
        *out++ = (pixel >> 11) * 255 / 31;
        *out++ = ((pixel >> 5) & 63) * 255 / 63;
        *out++ = (pixel & 31) * 255 / 31;
#else
        *out++ = (pixel & 31) * 255 / 31;
        *out++ = ((pixel >> 5) & 31) * 255 / 31;
        *out++ = ((pixel >> 10) & 31) * 255 / 31;
#endif
#else
        *out++ = pixel & 255;
        *out++ = (pixel >> 8) & 255;
        *out++ = (pixel >> 16) & 255;
#endif
    }
    return fwrite(rgb, 1, sizeof(rgb), file) == sizeof(rgb);
}

static int screenshot(const char* name) {
    FILE* file = fopen(name, "wb");
    if (!file) return 0;
    const int written = fprintf(file, "P6\n%d %d\n255\n", Width, Height) > 0 && write_pixels(file);
    return fclose(file) == 0 && written;
}

static FILE* start_audio(struct mCore* core, const char* video_path) {
#if HAVE_BLIP
    // Video encodes at 30 FPS, with one captured frame per two GBA frames.
    const int clock_rate = core->frameCycles(core)*60;
    for (int i=0; i<2; ++i) {
        blip_t* channel = core->getAudioChannel(core,i);
        blip_clear(channel);
        blip_set_rates(channel,clock_rate,AudioRate);
    }
    char path[2020];
    snprintf(path,sizeof(path),"%s.pcm",video_path);
    return fopen(path,"wb");
#else
    (void) core;
    (void) video_path;
    fprintf(stderr,"Audio capture needs mGBA development headers with the blip buffer API.\n");
    return NULL;
#endif
}

static int write_audio(struct mCore* core, FILE* file) {
#if HAVE_BLIP
    blip_t* left = core->getAudioChannel(core,0);
    blip_t* right = core->getAudioChannel(core,1);
    short pcm[2048];
    for (;;) {
        const int available = blip_samples_avail(left);
        if (available != blip_samples_avail(right)) return 0;
        if (!available) return 1;
        const int count = available < 1024 ? available : 1024;
        blip_read_samples(left,pcm,count,1);
        blip_read_samples(right,pcm+1,count,1);
        if (fwrite(pcm,2*sizeof(short),count,file) != (size_t) count) return 0;
    }
#else
    (void) core;
    (void) file;
    return 0;
#endif
}

static int save(struct mCore* core, const char* name) {
    void* data = NULL;
    const size_t size = core->savedataClone(core, &data);
    FILE* file = size ? fopen(name, "wb") : NULL;
    const size_t written = file ? fwrite(data, 1, size, file) : 0;
    const int closed = file ? fclose(file) : -1;
    free(data);
    return size && written == size && closed == 0;
}

static void log_message(struct mLogger* logger, int category, enum mLogLevel level,
                        const char* format, va_list args) {
    (void) logger;
    (void) category;
    if (level == mLOG_FATAL || level == mLOG_ERROR || level == mLOG_GAME_ERROR) {
        vfprintf(stderr, format, args);
        fputc('\n', stderr);
    }
}

int main(int argc, char** argv) {
    struct mLogger logger = {log_message, NULL};
    mLogSetDefaultLogger(&logger);
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "usage: %s ROM [SRAM]\n", argv[0]);
        return 2;
    }
    struct mCore* core = GBACoreCreate();
    if (!core || !core->init(core)) return 2;
    mCoreInitConfig(core, NULL);
    struct VFile* rom = VFileOpen(argv[1], O_RDONLY);
    if (!rom || !core->loadROM(core, rom)) {
        fprintf(stderr, "Cannot open ROM\n");
        return 2;
    }
    if (argc == 3) {
        struct VFile* sram = VFileOpen(argv[2], O_RDONLY);
        if (!sram || !core->loadTemporarySave(core, sram)) {
            fprintf(stderr, "Cannot open SRAM\n");
            return 2;
        }
    }
    core->setVideoBuffer(core, video, Width);
    core->reset(core);
    char line[2048], path[2000];
    int frames, count = 0, flips = 0;
    unsigned keys;
    unsigned page = 0;
    unsigned recorded = 0;
    FILE* recording = NULL;
    FILE* audio = NULL;
    while (fgets(line, sizeof(line), stdin)) {
        if (sscanf(line, "run %d %x", &frames, &keys) == 2) {
            core->setKeys(core, keys);
            for (int i = 0; i < frames; ++i) {
                core->runFrame(core);
                const unsigned current = core->busRead16(core, 0x04000000) & 16;
                flips += current != page;
                page = current;
                ++count;
                if (recording) {
                    if (!write_audio(core,audio)) return 1;
                    if ((++recorded & 1) == 0 && !write_pixels(recording)) return 1;
                }
            }
        } else if (sscanf(line, "record %1999[^\n]", path) == 1) {
            if (recording) return 2;
            recording = fopen(path, "wb");
            audio = start_audio(core,path);
            if (!recording || !audio) return 1;
            recorded = 0;
        } else if (strncmp(line, "stop-recording", 14) == 0) {
            if (!recording || fclose(recording) || fclose(audio)) return 1;
            recording = audio = NULL;
        } else if (sscanf(line, "shot %1999[^\n]", path) == 1) {
            if (!screenshot(path)) return 1;
        } else if (sscanf(line, "save %1999[^\n]", path) == 1) {
            if (!save(core, path)) return 1;
        } else if (strncmp(line, "reset", 5) == 0) {
            core->reset(core);
            page = 0;
        } else if (strncmp(line, "rate", 4) == 0) {
            printf("%d flips / %d frames\n", flips, count);
            count = flips = 0;
        } else if (strncmp(line, "sound", 5) == 0) {
            unsigned music = (core->busRead16(core, 0x040000C6) >> 15) & 1;
            unsigned effect = (core->busRead16(core, 0x040000D2) >> 15) & 1;
            printf("Sound %x\n", music | (effect << 1));
        } else {
            fprintf(stderr, "Unknown command: %s", line);
            return 2;
        }
    }
    if (recording && (fclose(recording) || fclose(audio))) return 1;
    mCoreConfigDeinit(&core->config);
    core->deinit(core);
    return 0;
}
