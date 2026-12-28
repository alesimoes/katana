/* wincompat_thread.h: o pthread usado pelo codigo comum, sobre SRWLOCK e variaveis de condicao do Win32. So entra por wincompat.h. */
#ifndef KATANA_WINCOMPAT_THREAD_H
#define KATANA_WINCOMPAT_THREAD_H
typedef SRWLOCK pthread_mutex_t;
#define PTHREAD_MUTEX_INITIALIZER SRWLOCK_INIT
#define pthread_mutex_init(m, a) (InitializeSRWLock(m), 0)
#define pthread_mutex_destroy(m) ((void)(m), 0)
#define pthread_mutex_lock(m) AcquireSRWLockExclusive(m)
#define pthread_mutex_unlock(m) ReleaseSRWLockExclusive(m)
#define pthread_mutex_trylock(m) (TryAcquireSRWLockExclusive(m) ? 0 : EBUSY)
typedef CONDITION_VARIABLE pthread_cond_t;
#define PTHREAD_COND_INITIALIZER CONDITION_VARIABLE_INIT
#define pthread_cond_init(c, a) (InitializeConditionVariable(c), 0)
#define pthread_cond_destroy(c) ((void)(c), 0)
#define pthread_cond_signal(c) WakeConditionVariable(c)
#define pthread_cond_broadcast(c) WakeAllConditionVariable(c)
#define pthread_cond_wait(c, m) (SleepConditionVariableSRW((c), (m), INFINITE, 0) ? 0 : EINVAL)
static inline int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t) {      /* prazo no relogio do dia */
    struct timespec n; timespec_get(&n, TIME_UTC);
    const long long ms = ((long long)t->tv_sec - n.tv_sec) * 1000 + (t->tv_nsec - n.tv_nsec) / 1000000;
    if (SleepConditionVariableSRW(c, m, ms <= 0 ? 0 : ms > 0x7fffffff ? 0x7fffffff : (DWORD)ms, 0)) return 0;
    return ETIMEDOUT;
}
typedef HANDLE pthread_t;
typedef struct { size_t stack; int detached; } pthread_attr_t;
#define PTHREAD_CREATE_DETACHED 1
#define pthread_attr_init(a) (memset((a), 0, sizeof *(a)), 0)
#define pthread_attr_destroy(a) ((void)(a), 0)
#define pthread_attr_setdetachstate(a, d) ((a)->detached = (d), 0)
#define pthread_attr_setstacksize(a, n) ((a)->stack = (n), 0)
typedef struct { void *(*fn)(void *); void *arg; } WcThread;
static DWORD WINAPI wc_thread(LPVOID p) {
    const WcThread t = *(WcThread *)p;
    free(p); t.fn(t.arg);
    return 0;
}
/* sem atributo, a pilha e a do Linux (8 MB reservados): o padrao do Windows, 1 MB, estoura nas funcoes com vetores grandes */
static inline int pthread_create(pthread_t *th, const pthread_attr_t *at, void *(*fn)(void *), void *arg) {
    WcThread *t = (WcThread *)malloc(sizeof *t);
    if (!t) return ENOMEM;
    t->fn = fn; t->arg = arg;
    const HANDLE h = CreateThread(NULL, at && at->stack ? at->stack : (size_t)8 << 20, wc_thread, t, 0x00010000 /* STACK_SIZE_PARAM_IS_A_RESERVATION */, NULL);
    if (!h) { free(t); return EAGAIN; }
    if (at && at->detached) CloseHandle(h);
    if (th) *th = h;
    return 0;
}
static inline int pthread_join(pthread_t t, void **r) { if (r) *r = NULL; WaitForSingleObject(t, INFINITE); CloseHandle(t); return 0; }      /* o retorno da funcao nao e guardado */
#define pthread_detach(t) CloseHandle(t)
#endif
