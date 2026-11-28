/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Correccion de reloj y sysconf para PS4 / OpenOrbis en Play 4 Now.
 * Adaptado de PSBox Cloud Gaming (src/platform/ps4/platform_ps4.cpp,
 * Copyright (C) 2026 RafaelNGP, GPL-3.0-or-later).
 *
 * NOTA (v1.12):
 *  - Se mantienen clock_gettime() (traduce CLOCK_MONOTONIC de musl=1 a FreeBSD=4)
 *    y sysconf() (_SC_NPROCESSORS_ONLN=6), ya verificados en arranque (diagnostic_4.log).
 *  - Se retiran las sobreescrituras de pthread_mutex_* / pthread_once / syscall() que
 *    entraban en conflicto con libSDL2 y el orden '-lc -lkernel' en SDL_Init() (signal=11).
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <errno.h>
#include <time.h>

extern int sceKernelClockGettime(int clockId, struct timespec* tp);

long sysconf(int name) {
    switch (name) {
    case 83:  /* musl _SC_NPROCESSORS_CONF */
    case 84:  /* musl _SC_NPROCESSORS_ONLN */
        return 6;
    case 30:  /* musl _SC_PAGESIZE */
        return 16384;
    case 2:   /* musl _SC_CLK_TCK */
        return 100;
    case 4:   /* musl _SC_OPEN_MAX */
        return 1024;
    default:
        errno = EINVAL;
        return -1;
    }
}

int clock_gettime(clockid_t id, struct timespec* ts) {
    int sceId;
    switch (id) {
    case 0:  /* musl CLOCK_REALTIME */
    case 5:  /* musl CLOCK_REALTIME_COARSE */
        sceId = 0;  /* FreeBSD CLOCK_REALTIME */
        break;
    case 1:  /* musl CLOCK_MONOTONIC */
    case 4:  /* musl CLOCK_MONOTONIC_RAW */
    case 6:  /* musl CLOCK_MONOTONIC_COARSE */
        sceId = 4;  /* FreeBSD CLOCK_MONOTONIC */
        break;
    case 7:  /* musl CLOCK_BOOTTIME */
        sceId = 5;  /* FreeBSD CLOCK_UPTIME */
        break;
    case 2:  /* musl CLOCK_PROCESS_CPUTIME_ID */
        sceId = 15;
        break;
    case 3:  /* musl CLOCK_THREAD_CPUTIME_ID */
        sceId = 14;
        break;
    default:
        errno = EINVAL;
        return -1;
    }
    int rc = sceKernelClockGettime(sceId, ts);
    if (rc != 0) {
        errno = (rc & 0xFF) ? (rc & 0xFF) : EINVAL;
        return -1;
    }
    return 0;
}
