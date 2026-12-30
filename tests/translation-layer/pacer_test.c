/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "husk-tl-pacer.h"
#include <stdio.h>

static int failures;
#define CHECK(c) do { int ok_ = (c); printf("%s %s\n", ok_ ? "ok  " : "FAIL", #c); failures += !ok_; } while (0)

int main(void)
{
    const uint64_t ms = 1000000, p = 1000000000ull / 30;
    uint64_t next = 0;
    CHECK(tl_pacer_wait(&next, 500 * ms, 0) == 0 && next == 0);                  /* off */
    CHECK(tl_pacer_wait(&next, 500 * ms, 30) == 0 && next == 500 * ms + p);      /* first frame */
    CHECK(tl_pacer_wait(&next, 510 * ms, 30) == 500 * ms + p - 510 * ms);        /* early: waits */
    CHECK(next == 500 * ms + 2 * p);
    uint64_t late = next + 5 * ms;
    CHECK(tl_pacer_wait(&next, late, 30) == 0 && next == late - 5 * ms + p);     /* a little late: cadence kept */
    CHECK(tl_pacer_wait(&next, 5000 * ms, 30) == 0 && next == 5000 * ms + p);    /* far behind: no burst */
    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures != 0;
}
