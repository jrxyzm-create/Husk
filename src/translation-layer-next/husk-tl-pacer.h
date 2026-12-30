/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A frame-rate cap: how long to wait before showing the next frame. Tested by tests/translation-layer/run_bionic_misc.sh. */
#pragma once
#include <stdint.h>

/* now and *next are monotonic nanoseconds; *next is when the following frame may be shown. Returns the nanoseconds to sleep.
 * A game that is slower than the cap never waits, and does not get a burst of fast frames afterwards. */
static inline uint64_t tl_pacer_wait(uint64_t *next, uint64_t now, int fps)
{
    if (fps <= 0) return 0;
    uint64_t period = 1000000000ull / (unsigned)fps;
    uint64_t due = *next;
    if (due <= now || due - now > period) {
        /* on time within one frame: keep the cadence; further behind: start again from now */
        *next = (due <= now && now - due < period) ? due + period : now + period;
        return 0;
    }
    *next = due + period;
    return due - now;
}
