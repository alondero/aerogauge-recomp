#include <pthread.h>
#include <stdlib.h>
#include <windows.h>

typedef void (*aero_thread_exit_dtor)(void*);

int __real___cxa_thread_atexit(aero_thread_exit_dtor dtor, void* object, void* dso);

struct aero_thread_exit_entry {
    aero_thread_exit_dtor dtor;
    void* object;
    struct aero_thread_exit_entry* next;
};

static pthread_once_t g_key_once = PTHREAD_ONCE_INIT;
static pthread_key_t g_key;
static int g_key_ready;
static DWORD g_main_thread_id;

__attribute__((constructor(101))) static void aero_thread_exit_record_main_thread(void) {
    g_main_thread_id = GetCurrentThreadId();
}

static void aero_thread_exit_run(void* head) {
    struct aero_thread_exit_entry* entry = head;
    while (entry != NULL) {
        while (entry != NULL) {
            struct aero_thread_exit_entry* next = entry->next;
            entry->dtor(entry->object);
            free(entry);
            entry = next;
        }
        entry = pthread_getspecific(g_key);
        pthread_setspecific(g_key, NULL);
    }
}

static void aero_thread_exit_create_key(void) {
    g_key_ready = pthread_key_create(&g_key, aero_thread_exit_run) == 0;
}

int __wrap___cxa_thread_atexit(aero_thread_exit_dtor dtor, void* object, void* dso) {
    if (GetCurrentThreadId() == g_main_thread_id) {
        return __real___cxa_thread_atexit(dtor, object, dso);
    }
    pthread_once(&g_key_once, aero_thread_exit_create_key);
    struct aero_thread_exit_entry* entry = g_key_ready ? malloc(sizeof *entry) : NULL;
    if (entry == NULL) {
        return __real___cxa_thread_atexit(dtor, object, dso);
    }
    entry->dtor = dtor;
    entry->object = object;
    entry->next = pthread_getspecific(g_key);
    if (pthread_setspecific(g_key, entry) != 0) {
        free(entry);
        return __real___cxa_thread_atexit(dtor, object, dso);
    }
    return 0;
}
