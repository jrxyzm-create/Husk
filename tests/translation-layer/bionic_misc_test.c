/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The added bionic entries: no name twice, and the ones Husk implements itself behave as bionic's do. */
#include "husk-tl-bionic.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static int guest_errno;
void tl_set_guest_errno(int e) { guest_errno = e; }
int tl_errno_to_guest(int e) { return e == ERANGE ? 34 : e; }

static void *find(const char *n)
{
    for (const tl_bionic_entry *e = tl_tab_misc; e->name; e++) if (!strcmp(e->name, n)) return e->addr;
    return NULL;
}

static int failures;
static int by(const void *a, const void *b, void *d) { return (*(const int *)a - *(const int *)b) * *(int *)d; }
#define CHECK(c) do { int ok_ = (c); printf("%s %s\n", ok_ ? "ok  " : "FAIL", #c); failures += !ok_; } while (0)

int main(void)
{
    for (const tl_bionic_entry *a = tl_tab_misc; a->name; a++) {
        if (!a->addr || find(a->name) != a->addr) { printf("FAIL bad entry %s\n", a->name); failures++; }
    }
    char buf[8] = { 0 };
    void *(*mp)(void *, const void *, size_t) = (void *(*)(void *, const void *, size_t))find("mempcpy");
    CHECK(mp(buf, "abc", 3) == buf + 3 && !strcmp(buf, "abc"));
    char *(*sn)(const char *, int) = (char *(*)(const char *, int))find("strchrnul");
    const char *s = "hello";
    CHECK(sn(s, 'l') == s + 2);
    CHECK(sn(s, 'z') == s + 5);
    CHECK(sn(s, 0) == s + 5);
    int (*fin)(double) = (int (*)(double))find("finite");
    CHECK(fin(1.0) == 1 && fin(1.0 / 0.0) == 0 && fin(0.0 / 0.0) == 0);
    double (*ri)(double) = (double (*)(double))find("rint");
    CHECK(ri(2.5) == 2.0);
    CHECK(!strcmp(tl_bionic_alias("open64"), "open") && !strcmp(tl_bionic_alias("strtol_l"), "strtol"));
    CHECK(tl_bionic_alias("open") == NULL);
    int v[] = { 3, 1, 2 }, dir = -1;
    void (*qs)(void *, size_t, size_t, int (*)(const void *, const void *, void *), void *);
    *(void **)&qs = find("qsort_r");
    qs(v, 3, sizeof(int), by, &dir);
    CHECK(v[0] == 3 && v[1] == 2 && v[2] == 1);
    void *(*ra)(void *, size_t, size_t) = (void *(*)(void *, size_t, size_t))find("reallocarray");
    CHECK(ra(NULL, (size_t)-1, 2) == NULL && guest_errno == 12);
    int (*mo)(int, int), (*sns)(int, int);
    *(void **)&mo = find("mallopt");
    *(void **)&sns = find("setns");
    CHECK(mo(-101, 0) == 1);
    guest_errno = 0;
    CHECK(sns(0, 0) == -1 && guest_errno == EPERM);
    intmax_t (*wi)(const wchar_t *, wchar_t **, int);
    *(void **)&wi = find("wcstoimax");
    guest_errno = 0;
    CHECK(wi(L"42", NULL, 10) == 42 && guest_errno == 0);
    CHECK(wi(L"99999999999999999999999999", NULL, 10) == INTMAX_MAX && guest_errno == 34);
    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures != 0;
}
