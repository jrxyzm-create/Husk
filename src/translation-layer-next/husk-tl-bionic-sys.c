/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * bionic exports that were not there, for ports that look every import up by name and stop at the first one missing. Those
 * with a meaning on iOS do the work; the Linux-only ones fail with ENOSYS (as on a kernel without them) and say so to the
 * caller. Tested on a host by tests/translation-layer/run_bionic_misc.sh.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include <errno.h>
#include <search.h>
#include <sys/times.h>
#include <wctype.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include "husk-tl-bionic.h"

enum { G_ENOSYS = 38, G_EINVAL = 22, G_ETIMEDOUT = 110, G_AT_FDCWD = -100, G_NOFOLLOW = 0x100 };
typedef struct { int64_t sec, usec; } g_timeval;

static int unsupported(void) { tl_set_guest_errno(G_ENOSYS); return -1; }
static void *none(void) { tl_set_guest_errno(G_ENOSYS); return NULL; }
static void nothing(void) {}

/* the three older ways to set a file's times, on the utimensat that already translates the guest's paths */
static int times_at(int dirfd, const char *path, const g_timeval *tv, int flags)
{
    int (*at)(int, const char *, const struct timespec *, int) = (int (*)(int, const char *, const struct timespec *, int))tl_bionic_find("utimensat");
    struct timespec ts[2];
    if (tv) for (int i = 0; i < 2; i++) {
        if (tv[i].usec < 0 || tv[i].usec >= 1000000) { tl_set_guest_errno(G_EINVAL); return -1; }
        ts[i] = (struct timespec){ (time_t)tv[i].sec, (long)tv[i].usec * 1000 };
    }
    if (!at) return unsupported();
    return at(dirfd, path, tv ? ts : NULL, flags);
}
static int b_futimes(int fd, const g_timeval *tv)
{
    int (*f)(int, const struct timespec *) = (int (*)(int, const struct timespec *))tl_bionic_find("futimens");
    struct timespec ts[2];
    if (tv) for (int i = 0; i < 2; i++) ts[i] = (struct timespec){ (time_t)tv[i].sec, (long)tv[i].usec * 1000 };
    return f ? f(fd, tv ? ts : NULL) : unsupported();
}
static int b_futimesat(int dirfd, const char *path, const g_timeval *tv) { return path ? times_at(dirfd, path, tv, 0) : b_futimes(dirfd, tv); }
static int b_lutimes(const char *path, const g_timeval *tv) { return times_at(G_AT_FDCWD, path, tv, G_NOFOLLOW); }

/* fd_set is the same bits on both; the signal mask is not applied */
static int b_pselect(int n, void *r, void *w, void *e, const struct timespec *t, const void *sigmask)
{
    (void)sigmask;
    int (*sel)(int, void *, void *, void *, g_timeval *) = (int (*)(int, void *, void *, void *, g_timeval *))tl_bionic_find("select");
    g_timeval tv;
    if (t) tv = (g_timeval){ t->tv_sec, t->tv_nsec / 1000 };
    return sel ? sel(n, r, w, e, t ? &tv : NULL) : unsupported();
}

static int b_sem_clockwait(void *sem, int clock, const struct timespec *until)
{
    int (*try_)(void *) = (int (*)(void *))tl_bionic_find("sem_trywait");
    if (!try_ || !until || until->tv_nsec < 0 || until->tv_nsec >= 1000000000L) { tl_set_guest_errno(G_EINVAL); return -1; }
    for (;;) {
        if (!try_(sem)) return 0;
        struct timespec now;
        clock_gettime(clock == 1 ? CLOCK_MONOTONIC : CLOCK_REALTIME, &now);
        if (now.tv_sec > until->tv_sec || (now.tv_sec == until->tv_sec && now.tv_nsec >= until->tv_nsec)) {
            tl_set_guest_errno(G_ETIMEDOUT);
            return -1;
        }
        nanosleep(&(struct timespec){ 0, 1000000 }, NULL);
    }
}
static int b_sem_timedwait_monotonic(void *sem, const struct timespec *until) { return b_sem_clockwait(sem, 1, until); }

static int b_pthread_getaffinity_np(long thread, size_t size, uint8_t *set)
{
    (void)thread;
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    if (!set || size < 8) return G_EINVAL;
    memset(set, 0, size);
    for (long i = 0; i < n && i < (long)size * 8; i++) set[i / 8] |= (uint8_t)(1u << (i % 8));
    return 0;
}
static int accepted(void) { return 0; }   /* affinity, priority and priority-inheritance hints: nothing to set here */

static int b_lockf(int fd, int cmd, off_t len) { TL_ERRNO_BEGIN(); int r = lockf(fd, cmd, len); TL_ERRNO_END(); return r; }
static ssize_t b_preadv(int fd, const struct iovec *v, int n, off_t at) { TL_ERRNO_BEGIN(); ssize_t r = preadv(fd, v, n, at); TL_ERRNO_END(); return r; }
static ssize_t b_pwritev(int fd, const struct iovec *v, int n, off_t at) { TL_ERRNO_BEGIN(); ssize_t r = pwritev(fd, v, n, at); TL_ERRNO_END(); return r; }
static int b_mbsinit(const uint32_t *state) { return !state || !*state; }
static void *b_memset_explicit(void *p, int c, size_t n) { memset(p, c, n); __asm__ volatile("" : : "r"(p) : "memory"); return p; }
static int b_timespec_get(struct timespec *ts, int base) { return base == 1 && !clock_gettime(CLOCK_REALTIME, ts) ? base : 0; }
static int b_syncfs(int fd) { (void)fd; sync(); return 0; }
static int b_isnan(double x) { return __builtin_isnan(x); }
static int b_isnanf(float x) { return __builtin_isnan(x); }
static int b_isinf(double x) { return __builtin_isinf(x); }
static int b_isinff(float x) { return __builtin_isinf(x); }
static int b_isfinite(double x) { return __builtin_isfinite(x); }
static int b_isfinitef(float x) { return __builtin_isfinite(x); }
static int b_isnormal(double x) { return __builtin_isnormal(x); }
static int b_isnormalf(float x) { return __builtin_isnormal(x); }

/* mkstemp and mkstemps on the guest's own open, which translates its paths. Flags are Linux's: O_RDWR|O_CREAT|O_EXCL. */
static int b_mkstemps(char *tmpl, int suffix)
{
    static const char set[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    int (*open_)(const char *, int, unsigned) = (int (*)(const char *, int, unsigned))tl_bionic_find("open");
    size_t n = tmpl ? strlen(tmpl) : 0;
    if (suffix < 0 || n < (size_t)suffix + 6 || memcmp(tmpl + n - suffix - 6, "XXXXXX", 6)) { tl_set_guest_errno(G_EINVAL); return -1; }
    if (!open_) return unsupported();
    char *x = tmpl + n - suffix - 6;
    for (int tries = 0; tries < 100; tries++) {
        for (int i = 0; i < 6; i++) x[i] = set[arc4random_uniform(sizeof(set) - 1)];
        int fd = open_(tmpl, 2 | 0x40 | 0x80, 0600);
        if (fd >= 0) return fd;
    }
    return -1;   /* the last open set the guest's errno */
}
static int b_mkstemp(char *tmpl) { return b_mkstemps(tmpl, 0); }

/* nftw over the guest's opendir, readdir and stat, so paths are translated and the callback gets the guest's struct stat.
 * st_mode is at byte 16 of aarch64's struct stat; d_type at 18 and d_name at 19 of bionic's dirent. FTW_MOUNT is ignored
 * and FTW_CHDIR refused. */
enum { G_FTW_F, G_FTW_D, G_FTW_DNR, G_FTW_DP, G_FTW_NS, G_FTW_SL, G_FTW_SLN };
typedef struct { int base, level; } g_ftw;
typedef int (*g_ftw_fn)(const char *, const void *, int, g_ftw *);
static int walk(char *path, size_t cap, g_ftw at, g_ftw_fn fn, int flags)
{
    int (*st)(const char *, void *) = (int (*)(const char *, void *))tl_bionic_find(flags & 1 ? "lstat" : "stat");
    void *(*opendir_)(const char *) = (void *(*)(const char *))tl_bionic_find("opendir");
    uint8_t *(*readdir_)(void *) = (uint8_t *(*)(void *))tl_bionic_find("readdir");
    int (*closedir_)(void *) = (int (*)(void *))tl_bionic_find("closedir");
    if (!st || !opendir_ || !readdir_ || !closedir_) return unsupported();
    uint64_t info[32] = { 0 };
    if (st(path, info)) {
        if (!at.level) return -1;
        return fn(path, info, G_FTW_NS, &at);
    }
    uint32_t mode;
    memcpy(&mode, (uint8_t *)info + 16, sizeof(mode));
    if ((mode & 0170000) == 0120000) return fn(path, info, G_FTW_SL, &at);
    if ((mode & 0170000) != 0040000) return fn(path, info, G_FTW_F, &at);
    void *dir = opendir_(path);
    if (!dir) return fn(path, info, G_FTW_DNR, &at);
    int r = 0;
    if (!(flags & 4)) r = fn(path, info, G_FTW_D, &at);
    size_t n = strlen(path);
    for (uint8_t *e; !r && (e = readdir_(dir));) {
        const char *name = (const char *)e + 19;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        int slash = n && path[n - 1] != '/';
        if (n + slash + strlen(name) + 1 > cap) continue;
        snprintf(path + n, cap - n, "%s%s", slash ? "/" : "", name);
        r = walk(path, cap, (g_ftw){ (int)n + slash, at.level + 1 }, fn, flags);
        path[n] = 0;
    }
    closedir_(dir);
    if (!r && (flags & 4)) r = fn(path, info, G_FTW_DP, &at);
    return r;
}
static int b_nftw(const char *root, g_ftw_fn fn, int fds, int flags)
{
    (void)fds;
    if (!root || !fn || strlen(root) >= 4096 || (flags & 8)) { tl_set_guest_errno(G_EINVAL); return -1; }
    char path[4096];
    snprintf(path, sizeof(path), "%s", root);
    const char *slash = strrchr(path, '/');
    return walk(path, sizeof(path), (g_ftw){ slash && slash[1] ? (int)(slash + 1 - path) : 0, 0 }, fn, flags);
}

static size_t b_fread_chk(void *buf, size_t size, size_t count, void *stream, size_t room)
{
    size_t (*read_)(void *, size_t, size_t, void *) = (size_t (*)(void *, size_t, size_t, void *))tl_bionic_find("fread");
    size_t total;
    if (__builtin_mul_overflow(size, count, &total) || total > room) abort();   /* as bionic: a buffer overflow stops */
    return read_ ? read_(buf, size, count, stream) : 0;
}
static int b_device_api_level(void)
{
    int (*get)(const char *, char *) = (int (*)(const char *, char *))tl_bionic_find("__system_property_get");
    char value[92] = { 0 };
    return get && get("ro.build.version.sdk", value) > 0 ? atoi(value) : -1;
}
static int b_getcpuclockid(long thread, int *clock) { (void)thread; (void)clock; return G_ENOSYS; }

static int b_getprotocol(const void *attr, int *protocol) { (void)attr; if (protocol) *protocol = 0; return 0; }
static int b_backtrace(void **frames, int n) { (void)frames; (void)n; return 0; }   /* no unwinder for guest frames: none found */

const tl_bionic_entry tl_tab_posix[] = {
    TL_DIRECT(strndup), TL_DIRECT(rand_r), TL_DIRECT(aligned_alloc), TL_DIRECT(wcstok), TL_DIRECT(iswgraph),
    TL_DIRECT(wctrans), TL_DIRECT(towctrans), TL_DIRECT(getsubopt), TL_DIRECT(times), TL_DIRECT(getpgrp), TL_DIRECT(getpgid),
    TL_DIRECT(hcreate), TL_DIRECT(hsearch), TL_DIRECT(hdestroy), TL_DIRECT(fabsf), TL_DIRECT(erff),
    TL_WRAP("pthread_mutexattr_getprotocol", b_getprotocol), TL_WRAP("backtrace", b_backtrace),
    TL_WRAP("sched_setscheduler", accepted), TL_WRAP("sched_setparam", accepted), TL_WRAP("nice", accepted),
    TL_WRAP("chown", unsupported), TL_WRAP("lchown", unsupported), TL_WRAP("fchownat", unsupported), TL_WRAP("chroot", unsupported),
    TL_WRAP("setsid", unsupported), TL_WRAP("setpgid", unsupported), TL_WRAP("seteuid", unsupported), TL_WRAP("setegid", unsupported),
    TL_WRAP("setreuid", unsupported), TL_WRAP("setregid", unsupported), TL_WRAP("setgroups", unsupported), TL_WRAP("unshare", unsupported),
    TL_WRAP("mkstemp", b_mkstemp), TL_WRAP("mkstemps", b_mkstemps), TL_WRAP("nftw", b_nftw), TL_WRAP("nftw64", b_nftw),
    TL_WRAP("__fread_chk", b_fread_chk), TL_WRAP("android_get_device_api_level", b_device_api_level),
    TL_WRAP("pthread_getcpuclockid", b_getcpuclockid), TL_DIRECT(pthread_getname_np),
    TL_DIRECT(arc4random), TL_DIRECT(abs), TL_DIRECT(round), TL_DIRECT(remainder),
    TL_WRAP("execvp", unsupported), TL_WRAP("process_vm_readv", unsupported),
    TL_WRAP("futimesat", b_futimesat), TL_WRAP("futimes", b_futimes), TL_WRAP("lutimes", b_lutimes),
    TL_WRAP("pselect", b_pselect), TL_WRAP("pselect64", b_pselect),
    TL_WRAP("sem_clockwait", b_sem_clockwait), TL_WRAP("sem_timedwait_monotonic_np", b_sem_timedwait_monotonic),
    TL_WRAP("pthread_getaffinity_np", b_pthread_getaffinity_np), TL_WRAP("pthread_setaffinity_np", accepted),
    TL_WRAP("pthread_setschedprio", accepted), TL_WRAP("pthread_mutexattr_setprotocol", accepted),
    TL_WRAP("mbsinit", b_mbsinit), TL_WRAP("memset_explicit", b_memset_explicit), TL_WRAP("timespec_get", b_timespec_get),
    TL_WRAP("syncfs", b_syncfs),
    TL_WRAP("isnan", b_isnan), TL_WRAP("isnanf", b_isnanf), TL_WRAP("isinf", b_isinf), TL_WRAP("isinff", b_isinff),
    TL_WRAP("isfinite", b_isfinite), TL_WRAP("isfinitef", b_isfinitef), TL_WRAP("isnormal", b_isnormal), TL_WRAP("isnormalf", b_isnormalf),
    TL_DIRECT(wctomb), TL_DIRECT(mblen), TL_DIRECT(wcswidth), TL_DIRECT(getloadavg), TL_WRAP("lockf", b_lockf), TL_WRAP("preadv", b_preadv), TL_WRAP("pwritev", b_pwritev),
    TL_WRAP("acct", unsupported),
    TL_WRAP("adjtimex", unsupported),
    TL_WRAP("clock_adjtime", unsupported),
    TL_WRAP("clone", unsupported),
    TL_WRAP("daemon", unsupported),
    TL_WRAP("delete_module", unsupported),
    TL_WRAP("init_module", unsupported),
    TL_WRAP("klogctl", unsupported),
    TL_WRAP("mlockall", unsupported),
    TL_WRAP("munlockall", unsupported),
    TL_WRAP("mlock2", unsupported),
    TL_WRAP("personality", unsupported),
    TL_WRAP("quotactl", unsupported),
    TL_WRAP("reboot", unsupported),
    TL_WRAP("sethostname", unsupported),
    TL_WRAP("setdomainname", unsupported),
    TL_WRAP("setfsgid", unsupported),
    TL_WRAP("setfsuid", unsupported),
    TL_WRAP("swapoff", unsupported),
    TL_WRAP("swapon", unsupported),
    TL_WRAP("umount", unsupported),
    TL_WRAP("umount2", unsupported),
    TL_WRAP("mseal", unsupported),
    TL_WRAP("process_madvise", unsupported),
    TL_WRAP("process_vm_writev", unsupported),
    TL_WRAP("pidfd_getfd", unsupported),
    TL_WRAP("pidfd_send_signal", unsupported),
    TL_WRAP("close_range", unsupported),
    TL_WRAP("copy_file_range", unsupported),
    TL_WRAP("statx", unsupported),
    TL_WRAP("renameat2", unsupported),
    TL_WRAP("vmsplice", unsupported),
    TL_WRAP("tee", unsupported),
    TL_WRAP("readahead", unsupported),
    TL_WRAP("signalfd", unsupported),
    TL_WRAP("signalfd64", unsupported),
    TL_WRAP("sched_getattr", unsupported),
    TL_WRAP("sched_setattr", unsupported),
    TL_WRAP("semctl", unsupported),
    TL_WRAP("semget", unsupported),
    TL_WRAP("semop", unsupported),
    TL_WRAP("semtimedop", unsupported),
    TL_WRAP("msgctl", unsupported),
    TL_WRAP("msgget", unsupported),
    TL_WRAP("msgrcv", unsupported),
    TL_WRAP("msgsnd", unsupported),
    TL_WRAP("shmctl", unsupported),
    TL_WRAP("shmdt", unsupported),
    TL_WRAP("shmget", unsupported),
    TL_WRAP("fexecve", unsupported),
    TL_WRAP("execlp", unsupported),
    TL_WRAP("execle", unsupported),
    TL_WRAP("execvpe", unsupported),
    TL_WRAP("forkpty", unsupported),
    TL_WRAP("openpty", unsupported),
    TL_WRAP("login_tty", unsupported),
    TL_WRAP("getpt", unsupported),
    TL_WRAP("posix_openpt", unsupported),
    TL_WRAP("sync_file_range", unsupported),
    TL_WRAP("lchmod", unsupported),
    TL_WRAP("getpwent", none),
    TL_WRAP("getgrent", none),
    TL_WRAP("getnetent", none),
    TL_WRAP("getprotoent", none),
    TL_WRAP("getservent", none),
    TL_WRAP("getutent", none),
    TL_WRAP("gethostent", none),
    TL_WRAP("getnetbyname", none),
    TL_WRAP("getnetbyaddr", none),
    TL_WRAP("getprotobynumber", none),
    TL_WRAP("gethostbyname2", none),
    TL_WRAP("pututline", none),
    TL_WRAP("setpwent", nothing),
    TL_WRAP("endpwent", nothing),
    TL_WRAP("setgrent", nothing),
    TL_WRAP("endgrent", nothing),
    TL_WRAP("sethostent", nothing),
    TL_WRAP("endhostent", nothing),
    TL_WRAP("setnetent", nothing),
    TL_WRAP("endnetent", nothing),
    TL_WRAP("setprotoent", nothing),
    TL_WRAP("endprotoent", nothing),
    TL_WRAP("setservent", nothing),
    TL_WRAP("endservent", nothing),
    TL_WRAP("setutent", nothing),
    TL_WRAP("endutent", nothing),
    { NULL, NULL }
};
