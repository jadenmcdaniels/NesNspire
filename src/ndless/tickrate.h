/* The speed of the timer behind platform_ticks(), checked against the
 * real-time clock.
 *
 * The timer is set up to count 32768 times a second, and on the CX II it
 * does (its speed test reports it against the real-time clock). On an older
 * CX it may not: one report (gameblabla/pocketsnes-nspire#13) had games at a
 * quarter of their speed with the FPS counter at 60/60, which is what a timer
 * counting about 8192 times a second does, as frames are timed by it. So
 * while the program runs, the timer is timed against the real-time clock's
 * seconds, and if it is more than 5% off, its count is turned into ticks at
 * the speed it was meant to have from then on. */
#ifndef TICKRATE_H
#define TICKRATE_H

#include <stddef.h>
#include <stdint.h>

/* Starts over, for a timer meant to count 'hz' times a second. */
void tick_rate_start(uint32_t hz);

/* A timer reading 'raw' (counting up) taken when the real-time clock read
 * 'seconds', as ticks at the meant speed. Every reading of the timer should
 * come here: the ones just before and after the clock's second changes time
 * it, over two stretches of 2 seconds or more that have to agree. Until the
 * timer is found to be off, the reading comes back as it is; when it is, the
 * ticks carry on from where they were, without a jump. */
uint32_t tick_rate_ticks(uint32_t raw, uint32_t seconds);

/* The timer's speed found some other way (an older CX's CPU clock), at the reading 'raw': the ticks carry on from
 * where they are, corrected if 'hz' is more than 5% off, as they are if not (0: nothing known, nothing changes).
 * The real-time clock check carries on and has the last word. (gpSP nspire_tickrate.h.) */
void tick_rate_assume(uint32_t raw, uint32_t hz);

/* Done checking (no more need for the real-time clock). */
int tick_rate_checked(void);

/* A line about it for the speed test results. */
void tick_rate_report(char *text, size_t size);

/* ---- An older CX's timers (gpSP 2.0 nspire/nspire.c, nspire_clock.c) ----
 *
 * Its clock word (0x900B0024, the setting in use), as Linux's clk-nspire.c reads it: the CPU's MHz and the
 * peripheral bus's (APB) Hz, 0 if the word is not one of an older CX at 60-300 MHz with the bus at most 66 MHz. */
uint32_t cx_cpu_mhz(uint32_t clock_word);
uint32_t cx_apb_hz(uint32_t clock_word);

/* A timer's speed timed against the CPU ('hz'): the first timer's 32 kHz selects give the crystal divided by a
 * power of two (2048-131072 a second, to 3%); another timer's clock is not known (the fast timer's may be the
 * bus's): any speed from 1 kHz to 100 MHz. 0: not taken. */
uint32_t cx_timer_rate(uint32_t hz, int any_rate);

/* The fast timer (0x90010000) counts the bus's clock divided by its prescale (control bits 2-3: 0, 4 = by 16,
 * 8 = by 256): that, exactly, if the timing against the CPU is within a factor of two of it (gpSP's log on the
 * CX CAS: 116948 a second by the real-time clock; the CPU's timing found 85955; 30 MHz / 256 = 117187). */
uint32_t cx_fast_timer_hz(uint32_t measured, uint32_t apb_hz, uint32_t prescale);

#endif
