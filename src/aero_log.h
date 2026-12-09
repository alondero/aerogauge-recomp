#ifndef AERO_LOG_H
#define AERO_LOG_H

#include <stdbool.h>


#if defined(_MSC_VER)
    #include <intrin.h>
    #define AERO_LOG_LOAD(ptr) (*(ptr))
    #define AERO_LOG_STORE(ptr, value) \
        _InterlockedExchange((volatile long*)(ptr), (long)(value))
#else
    #define AERO_LOG_LOAD(ptr) __atomic_load_n((ptr), __ATOMIC_ACQUIRE)
    #define AERO_LOG_STORE(ptr, value) __atomic_store_n((ptr), (value), __ATOMIC_RELEASE)
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef enum AeroLogLevel {
    AERO_LEVEL_ERROR = 0,
    AERO_LEVEL_WARN  = 1,
    AERO_LEVEL_INFO  = 2,
    AERO_LEVEL_DEBUG = 3,
    AERO_LEVEL_TRACE = 4
} AeroLogLevel;

extern volatile int g_aero_log_file_threshold;
extern volatile int g_aero_log_console_threshold;

bool aero_log_parse_args(int argc, char** argv);
const char* aero_log_last_error(void);

int aero_log_first_free_argument(void);

bool aero_log_initialize(void);
void aero_log_shutdown(void);
void aero_log_flush(void);

const char* aero_log_path(void);
bool aero_log_console_requested(void);
bool aero_log_stderr_available(void);
AeroLogLevel aero_log_level(void);

void aero_log_write(AeroLogLevel level, const char* tag, const char* format, ...);

#ifdef __cplusplus
}
#endif

static inline bool aero_log_would_emit(AeroLogLevel level) {
    return (int)level <= AERO_LOG_LOAD(&g_aero_log_file_threshold);
}

#define AERO_LOG_AT(level, tag, ...) \
    do { if (aero_log_would_emit(level)) aero_log_write((level), (tag), __VA_ARGS__); } while (0)

#define AERO_LOG(tag, ...)       AERO_LOG_AT(AERO_LEVEL_DEBUG, tag, __VA_ARGS__)
#define AERO_LOG_ERROR(tag, ...) AERO_LOG_AT(AERO_LEVEL_ERROR, tag, __VA_ARGS__)
#define AERO_LOG_WARN(tag, ...)  AERO_LOG_AT(AERO_LEVEL_WARN, tag, __VA_ARGS__)
#define AERO_LOG_INFO(tag, ...)  AERO_LOG_AT(AERO_LEVEL_INFO, tag, __VA_ARGS__)
#define AERO_LOG_DEBUG(tag, ...) AERO_LOG_AT(AERO_LEVEL_DEBUG, tag, __VA_ARGS__)
#define AERO_LOG_TRACE(tag, ...) AERO_LOG_AT(AERO_LEVEL_TRACE, tag, __VA_ARGS__)

#endif
