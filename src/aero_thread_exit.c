// Run C++ thread_local destructors while the exiting thread's storage is live.
//
// MinGW-w64 GCC uses emulated TLS. libgcc frees a thread's TLS block from a
// winpthreads key destructor, and winpthreads runs key destructors when a
// thread routine returns, before Windows notifies the C runtime's TLS
// callback, which runs the thread_local destructors registered through
// __cxa_thread_atexit (GCC bug 80816). Those destructors then free memory
// through freed objects. RT64, Plume, the runtime and the port keep
// thread_local containers on threads that exit during renderer setup and
// shutdown, and the result was heap corruption (issue #82).
//
// Linking with -Wl,--wrap=__cxa_thread_atexit routes every registration here.
// Each thread keeps its destructors in a list under a winpthreads key of its
// own. winpthreads releases keys from the highest index down. This key is
// created on the first registration, after libgcc created its TLS key for
// that object's storage, so it has the higher index and its destructor runs
// first. Destructors run newest first; any registered while they run are
// drained before returning, so they too see live storage.
//
// The main thread keeps the C runtime's registration: the process exits
// without releasing its pthread keys, and the C runtime runs its destructors.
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
