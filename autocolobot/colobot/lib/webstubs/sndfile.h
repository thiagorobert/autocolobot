/*
 * Autocolobot web build: a stand-in for libsndfile's <sndfile.h>, which has no Emscripten port.
 * The web build has no sound (OPENAL_SOUND=OFF), but common/resources/sndfile_wrapper.cpp is
 * compiled on every platform, so it needs these declarations. Opening a file always fails
 * ("no libsndfile in the web build"), which the wrapper already handles (IsOpen() == false).
 * Phase (c) may replace this with a small WAV/Ogg reader if the web build gets sound.
 *
 * The names and types mirror the subset of libsndfile's public API (LGPL-2.1) that
 * sndfile_wrapper uses; no libsndfile code is included.
 */
#pragma once

#include <stdint.h>

typedef int64_t sf_count_t;
typedef struct SNDFILE_tag SNDFILE;

typedef struct
{
    sf_count_t frames;
    int samplerate, channels, format, sections, seekable;
} SF_INFO;

typedef sf_count_t (*sf_vio_get_filelen)(void *user_data);
typedef sf_count_t (*sf_vio_seek)(sf_count_t offset, int whence, void *user_data);
typedef sf_count_t (*sf_vio_read)(void *ptr, sf_count_t count, void *user_data);
typedef sf_count_t (*sf_vio_write)(const void *ptr, sf_count_t count, void *user_data);
typedef sf_count_t (*sf_vio_tell)(void *user_data);

typedef struct
{
    sf_vio_get_filelen get_filelen;
    sf_vio_seek seek;
    sf_vio_read read;
    sf_vio_write write;
    sf_vio_tell tell;
} SF_VIRTUAL_IO;

enum { SFM_READ = 0x10, SFM_WRITE = 0x20, SFM_RDWR = 0x30 };
enum { SF_FALSE = 0, SF_TRUE = 1 };

#ifdef __cplusplus
extern "C" {
#endif

static inline SNDFILE* sf_open_virtual(SF_VIRTUAL_IO*, int, SF_INFO*, void*) { return 0; }
static inline int sf_close(SNDFILE*) { return 0; }
static inline const char* sf_strerror(SNDFILE*) { return "no libsndfile in the web build"; }
static inline sf_count_t sf_read_short(SNDFILE*, short*, sf_count_t) { return 0; }

#ifdef __cplusplus
}
#endif
