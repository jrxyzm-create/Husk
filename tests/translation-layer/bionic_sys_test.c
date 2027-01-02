/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include "husk-tl-bionic.h"
#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int failures, guest_errno, at_dirfd, at_flags;
static struct timespec at_ts[2];
#define CHECK(c) do { int ok_ = (c); printf("%s %s\n", ok_ ? "ok  " : "FAIL", #c); failures += !ok_; } while (0)

void tl_set_guest_errno(int e) { guest_errno = e; }
int tl_errno_to_guest(int e) { return e; }
static int fake_utimensat(int d, const char *p, const struct timespec ts[2], int flags)
{
    (void)p; at_dirfd = d; at_flags = flags; memcpy(at_ts, ts, sizeof(at_ts)); return 0;
}
/* the guest's file calls, faked over the host's */
static int fake_open(const char *p, int flags, unsigned mode) { return flags == (2 | 0x40 | 0x80) ? open(p, O_RDWR | O_CREAT | O_EXCL, mode) : -1; }
static int fake_stat(const char *p, void *out)
{
    struct stat st;
    if (lstat(p, &st)) return -1;
    uint32_t mode = st.st_mode;
    memcpy((uint8_t *)out + 16, &mode, sizeof(mode));
    return 0;
}
static uint8_t *fake_readdir(void *d)
{
    static uint8_t e[19 + 256];
    struct dirent *h = readdir(d);
    if (!h) return NULL;
    snprintf((char *)e + 19, 256, "%s", h->d_name);
    return e;
}
static int seen_files, seen_dirs;
static int visit(const char *path, const void *st, int type, int *ftw)
{
    (void)st;
    if (type == 0) seen_files += !strcmp(path + ftw[0], "f") && ftw[1] == 2;
    if (type == 3) seen_dirs++;
    return 0;
}
void *tl_bionic_find(const char *name)
{
    if (!strcmp(name, "open")) return (void *)fake_open;
    if (!strcmp(name, "stat") || !strcmp(name, "lstat")) return (void *)fake_stat;
    if (!strcmp(name, "opendir")) return (void *)opendir;
    if (!strcmp(name, "readdir")) return (void *)fake_readdir;
    if (!strcmp(name, "closedir")) return (void *)closedir;
    return !strcmp(name, "utimensat") ? (void *)fake_utimensat : NULL;
}

static void *find(const char *name)
{
    for (const tl_bionic_entry *e = tl_tab_posix; e->name; e++) if (!strcmp(e->name, name)) return e->addr;
    printf("FAIL %s is not in the table\n", name);
    failures++;
    return NULL;
}

int main(void)
{
    int (*at)(int, const char *, const int64_t *), (*lu)(const char *, const int64_t *), (*shm)(void), (*mb)(const uint32_t *);
    void *(*pw)(void);
    *(void **)&at = find("futimesat");
    *(void **)&lu = find("lutimes");
    *(void **)&shm = find("shmget");
    *(void **)&pw = find("getpwent");
    *(void **)&mb = find("mbsinit");
    int64_t tv[4] = { 10, 5, 20, 7 }, bad[4] = { 0, 1000000, 0, 0 };
    CHECK(at(7, "x", tv) == 0 && at_dirfd == 7 && at_flags == 0);
    CHECK(at_ts[0].tv_sec == 10 && at_ts[0].tv_nsec == 5000 && at_ts[1].tv_sec == 20 && at_ts[1].tv_nsec == 7000);
    CHECK(lu("x", tv) == 0 && at_dirfd == -100 && at_flags == 0x100);
    CHECK(at(7, "x", bad) == -1 && guest_errno == 22);
    CHECK(shm() == -1 && guest_errno == 38);
    CHECK(pw() == NULL);
    uint32_t clean = 0, mid = 1;
    CHECK(mb(NULL) && mb(&clean) && !mb(&mid));
    int (*mks)(char *);
    int (*tree)(const char *, int (*)(const char *, const void *, int, int *), int, int);
    *(void **)&mks = find("mkstemp");
    *(void **)&tree = find("nftw");
    char root[] = "/tmp/husk_sys_XXXXXX", sub[64], tmp[80], bad_name[] = "/tmp/none";
    CHECK(mkdtemp(root) != NULL);
    snprintf(sub, sizeof(sub), "%s/d", root);
    CHECK(mkdir(sub, 0700) == 0);
    snprintf(tmp, sizeof(tmp), "%s/tXXXXXX", sub);
    int fd = mks(tmp);
    CHECK(fd >= 0 && !strstr(tmp, "XXXXXX"));
    CHECK(mks(bad_name) == -1 && guest_errno == 22);
    close(fd);
    char file[80];
    snprintf(file, sizeof(file), "%s/f", sub);
    CHECK(rename(tmp, file) == 0);
    CHECK(tree(root, visit, 8, 1 | 4) == 0 && seen_files == 1 && seen_dirs == 2);
    unlink(file); rmdir(sub); rmdir(root);
    for (const tl_bionic_entry *a = tl_tab_posix; a->name; a++)
        for (const tl_bionic_entry *b = a + 1; b->name; b++)
            if (!strcmp(a->name, b->name)) { printf("FAIL %s is listed twice\n", a->name); failures++; }
    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures != 0;
}
