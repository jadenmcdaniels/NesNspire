/* The calculator under NesNspire (nes_platform.h).
 *
 * The screen. lcd_init(SCR_320x240_565) leaves the LCD controller (a PL111 at 0xC0000000) reading 16-bit pixels.
 * A CX before hardware revision W reads 240 lines of 320: the layout a game draws. The CX II and the hardware W
 * CX read 320 lines of 240, landscape pixel (x, y) at pixel 239 - y of line x. Either way a frame is written
 * into the next of three buffers of the program's own and the LCD is pointed at it (LCD_BASE), which it takes up
 * at its next refresh: nothing is copied and nothing tears. Any other screen gets Ndless's lcd_blit.
 * (PocketSNES frontend/platform_nspire.cpp: "flip"; ndspire src/app/platform_nspire.c.)
 *
 * The fast screen. On a CX before hardware W a game's frames can be 8-bit pixels instead: the PL111 looks each
 * up in its palette (256 entries at 0xC0000200, two to a word, each 5 bits of red, green and blue and green's
 * sixth in bit 15, the order of a 5:6:5 pixel's) when its control register's pixel size is 3 rather than 6: what
 * Ndless's lcd_init(SCR_320x240_8) sets. The same three buffers are used (their first halves) and flipped the
 * same way. The control register takes effect at once, in the middle of a refresh, so the LCD is first given a
 * buffer of zeros, which is black read either way, and the size is changed while it shows that (lcd_set_depth):
 * going from the menu to the game and back costs a black refresh, and never shows a picture read the wrong way.
 * The menu, the list and everything of the OS stay 16-bit.
 *
 * The timer. The first SP804 at 0x900C0000. On the CX II its clock select (0x900C0080) is shared with the OS's
 * USB timer and is never written: the timer is taken only if the OS does not run it, else its count is followed,
 * and its speed is timed against the CPU clock read from the clock register (ndspire's "own" and "borrowed").
 * On an older CX, gpSP 2.0's search (nspire/nspire.c cx_timers): the first timer at the 32768 Hz crystal, then
 * at the select the OS left; then, if the OS does not run them, the fast timer (0x90010000) as it is and at
 * 32 kHz, and the second timer's other half (0x900D0020). Some CX CAS run none of the first block's (the one
 * here: the fast timer, at the peripheral bus's clock). Only the timer's own two bits of the select are written
 * (gpSP's R11t: the word's other half is the block's other timer's, which the OS's USB code times its waits by).
 * The one that runs is timed against the CPU clock the clock register gives (a fast count divided down to near
 * 32768), and checked against the real-time clock while the program runs (tickrate.h). Without any, the device
 * layer starts no driver (no USB sound, controller, Bluetooth or drive). Everything is put back at exit: by the device layer's hand-back, the last thing the program does (plat_timer_hand_back), since its USB
 * shutdowns are timed by this clock.
 *
 * The wait. While a USB device wants the OS (dev/nspire_os.h nspire_os_wanted: a sound adapter's queue, a
 * controller's reports), the frame's spare time is slept in the OS a tick at a time; with nothing wanting it the
 * wait is the spin it always was. */
#include <os.h>
#include <libndls.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "nes_platform.h"
#include "touch.h"
#include "tickrate.h"
extern "C" {
#include "ptimer.h"
#include "dev/nspire_os.h"
}

#define REG(a) (*(volatile uint32_t *) (a))

/* ---------------------------------------------------------------- the timer ---- */

#define T(off)      REG(0x900C0000 + (off))
#define RTC_SECONDS REG(0x90090000)
#define TICK_HZ     32768u

enum { TIMER_NONE, TIMER_OWN, TIMER_BORROWED, TIMER_CX };
static int timer_mode;
static uint32_t saved_load, saved_control, saved_clock, raw_last, timer_rate;
static int saved_raised;   /* an older CX: the OS had the timer's raw interrupt raised */

/* An older CX: the timer used (its block's registers at the same offsets as the first's), how it was found */
#define TB(off)        REG(cx_base + (off))
#define TB_SELECT      REG((cx_base & ~0xFFu) + 0x80)          /* the block's clock select: one word for both */
#define TB_SHIFT       ((cx_base & 0x20u) ? 2u : 0u)           /* this timer's field: bits 1:0, or 3:2 at +0x20 */
#define KEEP_CLOCK     0xFFFFFFFFu
#define CX_CLOCK_NOW   REG(0x900B0024)
struct cx_timer { uint32_t base, field; int if_idle; const char *name; };
static const cx_timer cx_timers[] = {
    { 0x900C0000u, 2, 0, "first timer" },   /* field 2: Hackspire's 32 kHz */
    { 0x900C0000u, KEEP_CLOCK, 0, "first timer" },
    { 0x90010000u, KEEP_CLOCK, 1, "fast timer" },
    { 0x90010000u, 2, 1, "fast timer" },
    { 0x900D0020u, KEEP_CLOCK, 1, "second timer's other half" },
};
static uint32_t cx_base = 0x900C0000u, cx_field = KEEP_CLOCK, cx_prescale, cx_hz;
static char cx_tried[200];
static uint64_t scale32;        /* 32.32: ticks a count (ptimer.h) */
static uint32_t ticks_acc, frac_acc, fallback_ticks;
static uint32_t cpu_mhz;

static uint32_t read_cpu_mhz(void)
{
    /* the CX II: 12 MHz x bits 24-29 of 0x90140030 (x33 = 396; x24 = 288 on USB power). Read only. */
    if (is_cx2) return ((REG(0x90140030) >> 24) & 0x3F) * 12;
    /* an older CX: its clock word (tickrate.h cx_cpu_mhz; 132 MHz as the OS has it) */
    if (!is_classic) return cx_cpu_mhz(CX_CLOCK_NOW);
    return 0;
}

static uint32_t irqs_off(void)
{
    uint32_t old, off;
    __asm__ volatile ("mrs %0, cpsr\n\torr %1, %0, #0xC0\n\tmsr cpsr_c, %1" : "=r" (old), "=r" (off) : : "memory");
    return old;
}
static void irqs_restore(uint32_t old) { __asm__ volatile ("msr cpsr_c, %0" : : "r" (old) : "memory"); }

/* an older CX: the timer at cx_base free running from its top, 32-bit, no interrupt, divided by cx_prescale */
static void cx_run(void)
{
    TB(0x08) = 0;
    TB(0x00) = 0xFFFFFFFFu;
    TB(0x08) = 0x82 | cx_prescale;
}

/* its own field of the select as the OS had it (the other timer's bits as they are now) */
static void cx_put_back(void)
{
    TB(0x08) = 0;
    if (!saved_raised) TB(0x0C) = 1;   /* its raw interrupt, unless the OS had it raised (gpSP QUIT6) */
    if (cx_field != KEEP_CLOCK) {
        uint32_t now = TB_SELECT, back = (now & ~(3u << TB_SHIFT)) | (saved_clock & (3u << TB_SHIFT));
        if (back != now) TB_SELECT = back;
    }
    TB(0x00) = saved_load;
    TB(0x08) = saved_control;
}

/* gpSP's timer_try: 1 if the timer moves (then it is the one used), else it is put back */
static int cx_try(const cx_timer *t)
{
    size_t n = strlen(cx_tried);
    cx_base = t->base;
    cx_field = t->field;
    uint32_t control = TB(0x08);
    if (t->if_idle && (control & 0x80)) {
        snprintf(cx_tried + n, sizeof cx_tried - n, "%s%s: the OS runs it", n ? "; " : "", t->name);
        return 0;
    }
    saved_load = TB(0x00);
    saved_control = control;
    saved_clock = TB_SELECT;
    saved_raised = (TB(0x10) & 1) != 0;
    TB(0x08) = 0;
    if (t->field != KEEP_CLOCK) {
        uint32_t want = (saved_clock & ~(3u << TB_SHIFT)) | (t->field << TB_SHIFT);
        if (want != saved_clock) TB_SELECT = want;
    }
    cx_prescale = 0;
    cx_run();
    /* 40000 reads take 5 to 20 ms: a 32 kHz timer moves a hundred times or more */
    uint32_t first = TB(0x04);
    for (int i = 0; i < 40000; i++)
        if (TB(0x04) != first) {
            snprintf(cx_tried + n, sizeof cx_tried - n, "%s%s%s: runs", n ? "; " : "", t->name,
                     t->field == KEEP_CLOCK ? "" : " at 32 kHz");
            return 1;
        }
    cx_put_back();
    snprintf(cx_tried + n, sizeof cx_tried - n, "%s%s%s: doesn't run", n ? "; " : "", t->name,
             t->field == KEEP_CLOCK ? "" : " at 32 kHz");
    return 0;
}

/* the running timer's speed against the CPU clock: 0.2 s of a loop of 4 cycles a turn (SUBS 1, a taken branch 3,
 * from the instruction cache) at the clock the clock word gives; 0 if not known (gpSP nspire_cx_timer_hz) */
static uint32_t cx_time_it(void)
{
    if (!cpu_mhz) return 0;
    uint32_t loops = cpu_mhz * 50000, cpsr = irqs_off();
    uint32_t start = ~TB(0x04);
    __asm__ volatile ("1: subs %0, %0, #1\n\tbne 1b" : "+r" (loops) : : "cc");
    uint32_t ticks = ~TB(0x04) - start;
    irqs_restore(cpsr);
    /* any speed but at the first timer's 32 kHz select (gpSP's rule; the select the OS left: not known either) */
    return cx_timer_rate(ticks * 5, cx_base != 0x900C0000u || cx_field == KEEP_CLOCK);
}

static void timer_init(void)
{
    saved_load = T(0x00);
    saved_control = T(0x08);
    timer_mode = TIMER_NONE;
    if (is_cx2) {
        int os_runs = (saved_control & SP804_ENABLE) != 0;
        if (os_runs && (!(saved_control & SP804_32BIT) || (saved_control & SP804_ONESHOT)))
            return;   /* one-shot or 16-bit: the OS's; not followed, not taken */
        if (os_runs) timer_mode = TIMER_BORROWED;
        else {
            T(0x08) = 0;
            T(0x00) = 0xFFFFFFFFu;
            T(0x08) = 0x82;   /* enabled, free running, 32-bit, no interrupt */
            timer_mode = TIMER_OWN;
        }
        /* time it: 4,000,000 turns of SUBS + taken branch = 16M CPU cycles */
        uint32_t mhz = cpu_mhz ? cpu_mhz : 396, loops = 4000000;
        uint32_t a = T(0x04);
        __asm__ volatile ("1: subs %0, %0, #1\n\tbne 1b" : "+r" (loops) : : "cc");
        uint32_t b = T(0x04);
        uint32_t moved = a - b;   /* counts down */
        if (timer_mode == TIMER_BORROWED && (saved_control & SP804_PERIODIC) && b > a) moved = a + (saved_load - b) + 1;
        scale32 = ptimer_scale(moved, mhz, &timer_rate);
        if (!scale32 || (timer_mode == TIMER_BORROWED && !ptimer_borrowable(saved_control, saved_load, timer_rate))) {
            if (timer_mode == TIMER_OWN) { T(0x08) = 0; T(0x0C) = 1; T(0x00) = saved_load; T(0x08) = saved_control; }
            timer_mode = TIMER_NONE;
            return;
        }
        raw_last = T(0x04);
        return;
    }
    /* an older CX: gpSP's search */
    cx_tried[0] = 0;
    int found = 0;
    for (unsigned i = 0; i < sizeof cx_timers / sizeof cx_timers[0] && !found; i++) found = cx_try(&cx_timers[i]);
    if (!found) {
        cx_base = 0x900C0000u;   /* (for the logs) */
        cx_field = KEEP_CLOCK;
        return;
    }
    tick_rate_start(TICK_HZ);
    timer_mode = TIMER_CX;
    cx_hz = cx_time_it();
    if (cx_hz > 16 * TICK_HZ) {   /* a fast count divided down to near 32768: the real-time clock check times it too */
        cx_prescale = cx_hz > 256 * TICK_HZ ? 8 : 4;
        cx_run();
        cx_hz = cx_time_it();
    }
    if (cx_base == 0x90010000u) cx_hz = cx_fast_timer_hz(cx_hz, cx_apb_hz(CX_CLOCK_NOW), cx_prescale);
    tick_rate_assume(~TB(0x04), cx_hz);
}

uint32_t plat_ticks(void)
{
    switch (timer_mode) {
    case TIMER_OWN:
    case TIMER_BORROWED:
        return ptimer_follow(T(0x04), &raw_last, timer_mode == TIMER_BORROWED && (saved_control & SP804_PERIODIC),
                             saved_load, scale32, &frac_acc, &ticks_acc);
    case TIMER_CX:
        return tick_rate_ticks(~TB(0x04), tick_rate_checked() ? 0 : RTC_SECONDS);
    }
    return fallback_ticks;
}

static void timer_restore(void)
{
    if (timer_mode) fallback_ticks = plat_ticks();   /* the ticks go on from where they were, by waiting only */
    if (timer_mode == TIMER_OWN) {
        T(0x08) = 0;
        T(0x0C) = 1;   /* clear its raw interrupt */
        T(0x00) = saved_load;
        T(0x08) = saved_control;
    } else if (timer_mode == TIMER_CX) {
        cx_put_back();
    }
    timer_mode = TIMER_NONE;
}

int plat_timer_runs(void) { return timer_mode != TIMER_NONE; }
void plat_timer_hand_back(void) { timer_restore(); }
uint32_t plat_rtc_seconds(void) { return RTC_SECONDS; }

void plat_timer_text(char *text, unsigned size)
{
    static const char *const kind[] = { "none (the ticks move by waiting)", "own (the OS did not run it)",
                                        "borrowed (the OS's count followed, nothing written)", "an older CX's" };
    if (is_cx2) {
        snprintf(text, size, "timer 900C0000: %s; at start load %08lx control %08lx; CPU %lu MHz", kind[timer_mode],
                 (unsigned long) saved_load, (unsigned long) saved_control, (unsigned long) cpu_mhz);
        return;
    }
    snprintf(text, size, "timer %08lx: %s (%s), %lu a second%s; at start load %08lx control %08lx select %08lx; "
             "CPU %lu MHz", (unsigned long) cx_base, kind[timer_mode], cx_tried, (unsigned long) cx_hz,
             cx_prescale == 8 ? " (by 256)" : cx_prescale == 4 ? " (by 16)" : "", (unsigned long) saved_load,
             (unsigned long) saved_control, (unsigned long) saved_clock, (unsigned long) cpu_mhz);
}

void plat_timer_words(uint32_t w[6])
{
    uint32_t base = is_cx2 ? 0x900C0000u : cx_base;
    w[0] = REG(base + 0x00);
    w[1] = REG(base + 0x04);
    w[2] = REG(base + 0x08);
    w[3] = REG((base & ~0xFFu) + 0x80);
    w[4] = REG(base + 0x10);
    w[5] = (uint32_t) timer_mode;
}
uint32_t plat_cpu_mhz(void) { return cpu_mhz; }
uint32_t plat_time(void) { return (uint32_t) time(NULL); }

/* Bounded twice: never more than a second, and never more polls than a second holds at any clock (a timer that
 * stops while the program runs costs one long frame, not a hang). */
void plat_wait_until(uint32_t tick)
{
    if (!timer_mode) {
        if ((int32_t) (tick - fallback_ticks) > 0) fallback_ticks = tick;
        return;
    }
    if ((int32_t) (tick - plat_ticks()) > (int32_t) TICK_HZ) return;
    if (!nspire_os_wanted) {
        for (uint32_t i = 0; i < 20000000u && (int32_t) (tick - plat_ticks()) > 0; i++) {}
        return;
    }
    /* gpSP's rule (nspire/nspire.c nspire_wait_until): a device wants the OS: its tasks get the spare time, a
     * tick's sleep whenever the OS's tick comes before 'tick' (those sleeps count as idle) */
    nspire_os_idle = 1;
    for (uint32_t i = 0; i < 20000000u && (int32_t) (tick - plat_ticks()) > 0; i++)
        if (nspire_os_wanted) nspire_os_sleep_before(tick);
    nspire_os_idle = 0;
}

/* ---------------------------------------------------------------- the keys ---- */

static uint32_t keys_now[5], keys_old[5];   /* the keypad's four words, then the touchpad's own keys (touch.h) */
static int has_pad;
static uint32_t pad_arrows, pad_more, pad_read_at;   /* the touchpad's last keys, and when they were read */
static unsigned own_corners;
static touch_t touch;
static int pad_kept;
plat_times_t plat_times;

void plat_own_corners(unsigned corners) { own_corners = corners; }
int plat_swiped(void) { return touch_swiped(&touch); }

static void poll_keys(int fast, int ways)
{
    volatile uint32_t *kp = (volatile uint32_t *) 0x900E0010;
    memcpy(keys_old, keys_now, sizeof keys_now);
    keys_now[0] = kp[0] | (on_key_pressed() ? 0x200 : 0);
    keys_now[1] = kp[1];
    keys_now[2] = kp[2];
    keys_now[3] = kp[3];
    /* on touchpad keypads the arrows come from the pad */
    if (has_pad) {
        uint32_t t0 = plat_ticks();
        /* (without a timer the ticks stand still in fast forward: read every frame then) */
        if (fast && pad_kept && timer_mode && t0 - pad_read_at < TICK_HZ / 60) {
            keys_now[3] = (keys_now[3] & 0xFF00FFFD) | pad_arrows;
            keys_now[4] = pad_more;
            return;
        }
        touchpad_report_t report;
        memset(&report, 0, sizeof report);
        touchpad_scan(&report);
        plat_times.pad_ticks += plat_ticks() - t0;
        plat_times.pad_reads++;
        touchpad_info_t *info = touchpad_getinfo();   /* (kept by Ndless: the scan has just asked) */
        touch_in in = { report.contact != 0, 1, 0, report.x, report.y, info ? info->width : 0 };
        switch ((tpad_arrow_t) report.arrow) {
        case TPAD_ARROW_UP:        in.clicked = TOUCH_UP; break;
        case TPAD_ARROW_UPRIGHT:   in.clicked = TOUCH_UP | TOUCH_RIGHT; break;
        case TPAD_ARROW_RIGHT:     in.clicked = TOUCH_RIGHT; break;
        case TPAD_ARROW_RIGHTDOWN: in.clicked = TOUCH_DOWN | TOUCH_RIGHT; break;
        case TPAD_ARROW_DOWN:      in.clicked = TOUCH_DOWN; break;
        case TPAD_ARROW_DOWNLEFT:  in.clicked = TOUCH_DOWN | TOUCH_LEFT; break;
        case TPAD_ARROW_LEFT:      in.clicked = TOUCH_LEFT; break;
        case TPAD_ARROW_LEFTUP:    in.clicked = TOUCH_UP | TOUCH_LEFT; break;
        case TPAD_ARROW_CLICK:     break;
        default:                   in.pressed = 0; break;
        }
        touch_look(&touch, &in, ways, own_corners, &pad_arrows, &pad_more);
        keys_now[3] = (keys_now[3] & 0xFF00FFFD) | pad_arrows;
        keys_now[4] = pad_more;
        pad_read_at = t0;
        pad_kept = fast;
    }
}

void plat_poll(void) { poll_keys(0, 4); }
void plat_poll_game(int fast) { poll_keys(fast, 8); }

int plat_keys_raw(void)
{
    volatile uint32_t *kp = (volatile uint32_t *) 0x900E0010;
    if (kp[0] | kp[1] | kp[2] | kp[3]) return 1;
    if (on_key_pressed()) return 1;
    touchpad_report_t report;
    memset(&report, 0, sizeof report);
    touchpad_scan(&report);   /* (Ndless: nothing pressed without a touchpad) */
    return report.pressed != 0;
}

int plat_key_down(int key)
{
    if (key <= 0 || key > TOUCH_LAST) return 0;
    return (keys_now[(key - 1) >> 5] >> ((key - 1) & 31)) & 1;
}

int plat_key_pressed(int key)
{
    if (key <= 0 || key > TOUCH_LAST) return 0;
    return ((keys_now[(key - 1) >> 5] & ~keys_old[(key - 1) >> 5]) >> ((key - 1) & 31)) & 1;
}

/* ---------------------------------------------------------------- the screen ---- */

#define LCD_BASE    REG(0xC0000010)
#define LCD_CURRENT REG(0xC000002C)   /* the address the LCD reads now */
#define PIXELS      (PLAT_W * PLAT_H)
#define FRAMES      3

enum { OUT_BLIT = -1 };   /* else PLAT_LANDSCAPE or PLAT_PORTRAIT */

/* The program is loaded at the OS malloc's alignment, so the buffers start at the first cache line boundary
 * inside frame_mem: no variable shares a 32-byte line with a pixel the LCD reads. */
static uint16_t frame_mem[FRAMES * PIXELS + 16];
static uint16_t *frame[FRAMES];
static uint32_t frame_phys[FRAMES];     /* where the LCD reads them */
static uint32_t frame_look[FRAMES];     /* what each was last made black for */
static int frame_fresh[FRAMES];         /* ... if ever */
static int output = OUT_BLIT, next_frame, lcd_ours;
static uint16_t *drawing;
static uint32_t os_lcd_base;

#define LCD_CONTROL REG(0xC0000018)
#define LCD_PALETTE ((volatile uint32_t *) 0xC0000200)
static int lcd_depth = 16;          /* bits a pixel the LCD reads now */
static int drawing_depth;           /* ... and of the frame being drawn */
static uint8_t frame_depth[FRAMES]; /* what each buffer was last made black as */
static int palette_lost = 1;
static uint16_t palette_now[256];   /* the LCD's palette as written (its own format) */

/* Writes back and drops a range's cached lines. */
static void flush_dcache(const void *start, size_t size)
{
    uintptr_t a = (uintptr_t) start & ~31u, end = (uintptr_t) start + size;
    for (; a < end; a += 32) __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" : : "r" (a));
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" : : "r" (0));
}

static void drain_write_buffer(void)
{
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" : : "r" (0) : "memory");
}

/* The physical address of a virtual one from the MMU's tables, as Ndless's lcd_compat reads them (the tables are
 * mapped 1:1); a second-level table is only read when it sits in a 1:1 mapped section. 0xFFFFFFFF/E: none. */
static uint32_t mmu_lookup(uint32_t va)
{
    uint32_t ttb;
    __asm__ volatile ("mrc p15, 0, %0, c2, c0, 0" : "=r" (ttb));
    const uint32_t *table = (const uint32_t *) (ttb & 0xFFFFC000);
    uint32_t d1 = table[va >> 20];
    switch (d1 & 3) {
    case 2: return (d1 & 0xFFF00000) | (va & 0xFFFFF);
    case 0: return 0xFFFFFFFF;
    }
    uint32_t pt = (d1 & 3) == 1 ? (d1 & 0xFFFFFC00) : (d1 & 0xFFFFF000);
    uint32_t pt_section = table[pt >> 20];
    if ((pt_section & 3) != 2 || (pt_section & 0xFFF00000) != (pt & 0xFFF00000)) return 0xFFFFFFFE;
    uint32_t d2 = (d1 & 3) == 1 ? ((const uint32_t *) pt)[(va >> 12) & 0xFF] : ((const uint32_t *) pt)[(va >> 10) & 0x3FF];
    switch (d2 & 3) {
    case 1: return (d2 & 0xFFFF0000) | (va & 0xFFFF);   /* 64 KB page */
    case 2: return (d2 & 0xFFFFF000) | (va & 0xFFF);    /* 4 KB page */
    case 3: return (d2 & 0xFFFFFC00) | (va & 0x3FF);    /* 1 KB page */
    }
    return 0xFFFFFFFF;
}

/* Where the LCD would read a buffer, or 0 if it is not mapped or not in one piece. */
static uint32_t buffer_physical(const uint16_t *buffer)
{
    uint32_t va = (uint32_t) buffer, pa = mmu_lookup(va);
    if (pa >= 0xFFFFFFFE) return 0;
    for (uint32_t off = 1024; off < PIXELS * 2; off += 1024)
        if (mmu_lookup(va + off) != pa + off) return 0;
    return pa;
}

/* The LCD's layout from its registers: clocks a line (timing 2), lines (timing 1), 5:6:5 pixels (control). */
static int lcd_layout_is(uint32_t width, uint32_t height)
{
    uint32_t clocks_per_line = ((REG(0xC0000008) >> 16) & 0x3FF) + 1;
    uint32_t lines = (REG(0xC0000004) & 0x3FF) + 1;
    uint32_t bpp = (REG(0xC0000018) >> 1) & 7;
    return clocks_per_line == width && lines == height && bpp == 6;
}

static void screen_setup(void)
{
    os_lcd_base = LCD_BASE;
    lcd_ours = 1;
    lcd_depth = 16;
    output = OUT_BLIT;
    int all = 1;
    for (int k = 0; k < FRAMES; k++) {
        frame_phys[k] = buffer_physical(frame[k]);
        frame_fresh[k] = 0;
        if (!frame_phys[k]) all = 0;
    }
    if (lcd_layout_is(PLAT_H, PLAT_W)) {
        /* without a lookup of where the buffers are, only a CX II is known to show them from where they are mapped */
        if (!all && is_cx2) {
            for (int k = 0; k < FRAMES; k++) frame_phys[k] = (uint32_t) frame[k];
            all = 1;
        }
        if (all) output = PLAT_PORTRAIT;
    } else if (lcd_layout_is(PLAT_W, PLAT_H)) {
        if (all) output = PLAT_LANDSCAPE;
    }
}

int plat_init(void)
{
    has_pad = is_touchpad;
    cpu_mhz = read_cpu_mhz();
    if (!lcd_init(SCR_320x240_565)) return 0;
    timer_init();
    uint16_t *base = (uint16_t *) (((uintptr_t) frame_mem + 31) & ~(uintptr_t) 31);
    for (int k = 0; k < FRAMES; k++) frame[k] = base + k * PIXELS;
    memset(frame_mem, 0, sizeof frame_mem);
    flush_dcache(frame_mem, sizeof frame_mem);   /* never read afterwards */
    screen_setup();
    return 1;
}

static void lcd_set_depth(int depth);

static void lcd_hand_back(void)
{
    if (!lcd_ours) return;
    lcd_ours = 0;
    lcd_set_depth(16);
    if (os_lcd_base) LCD_BASE = os_lcd_base;
    lcd_init(SCR_TYPE_INVALID);
}

void plat_suspend(void) { lcd_hand_back(); }

void plat_resume(void)
{
    if (lcd_ours) return;
    if (lcd_init(SCR_320x240_565)) screen_setup();
}

/* The screen back. The timer stays until the device layer's hand-back (plat_timer_hand_back, from the exit
 * handler main's return runs last). */
void plat_shutdown(void)
{
    lcd_hand_back();
}

int plat_layout(void) { return output == PLAT_PORTRAIT ? PLAT_PORTRAIT : PLAT_LANDSCAPE; }

const char *plat_output_name(void)
{
    return output == PLAT_PORTRAIT ? "turned flip" : output == PLAT_LANDSCAPE ? "flip" : "lcd_blit";
}

/* The LCD reads the buffer about to be written only when frames come faster than it refreshes: wait for it to
 * move on (bounded: an LCD that stopped costs a moment, not a hang). */
static void lcd_leave(int k)
{
    uint32_t start = frame_phys[k], end = start + PIXELS * 2, at = LCD_CURRENT;
    if (at < start || at >= end) return;
    uint32_t t0 = plat_ticks();
    for (int polls = 0; polls < 1000000; polls++) {
        at = LCD_CURRENT;
        if (at < start || at >= end) break;
    }
    plat_times.lcd_wait += plat_ticks() - t0;
}

int plat_refresh_rate10(void)
{
    if (!timer_mode || output == OUT_BLIT) return 0;
    /* a refresh starts where the address the LCD reads goes back; each one bounded to a tenth of a second */
    uint32_t first = 0, now = 0;
    for (int n = 0; n <= 4; n++) {
        uint32_t t0 = plat_ticks(), last = LCD_CURRENT;
        for (;;) {
            uint32_t at = LCD_CURRENT;
            now = plat_ticks();
            if (at < last) break;
            last = at;
            if (now - t0 > TICK_HZ / 10) return 0;
        }
        if (n == 0) first = now;
    }
    return now == first ? 0 : (int) ((4u * 10u * TICK_HZ + (now - first) / 2) / (now - first));
}

/* ---- the fast screen ---- */

int plat_fast_screen(void) { return output == PLAT_LANDSCAPE && has_colors && !is_cx2; }

/* a 5:6:5 colour as the palette holds one */
static uint16_t palette_entry(uint16_t c) { return (uint16_t) (((c >> 1) & 0x7FE0) | (c & 0x1F) | ((c & 0x20) << 10)); }

static void palette_write(int first, int count)
{
    for (int w = first >> 1; w <= (first + count - 1) >> 1; w++)
        LCD_PALETTE[w] = palette_now[2 * w] | ((uint32_t) palette_now[2 * w + 1] << 16);
}

void plat_palette8(int first, const uint16_t *colors, int count)
{
    if (first < 1 || count < 1 || first + count > PLAT_GRAY_FIRST) return;
    for (int i = 0; i < count; i++) palette_now[first + i] = palette_entry(colors[i]);
    palette_write(first, count);
}

/* The LCD reads buffer k (its refresh after LCD_BASE was pointed there has begun). Bounded as lcd_leave is. */
static void lcd_arrive(int k)
{
    uint32_t start = frame_phys[k], end = start + PIXELS * 2;
    for (int polls = 0; polls < 3000000; polls++) {
        uint32_t at = LCD_CURRENT;
        if (at >= start && at < end) break;
    }
}

/* The size of the pixels the LCD reads: 16 or 8 bits. Through a black buffer, so nothing is seen read wrongly. */
static void lcd_set_depth(int depth)
{
    if (output != PLAT_LANDSCAPE || lcd_depth == depth) return;
    int k = next_frame;
    lcd_leave(k);
    memset(frame[k], 0, PIXELS * 2);
    frame_fresh[k] = 0;
    if (depth == 8) {
        /* black at 0 and everywhere a frame's colours are not yet; the 16 greys */
        memset(palette_now, 0, sizeof palette_now);
        for (int g = 0; g < 16; g++)
            palette_now[PLAT_GRAY_FIRST + g] = palette_entry((uint16_t) (((g * 31 / 15) << 11) | ((g * 63 / 15) << 5) | (g * 31 / 15)));
        palette_write(0, 256);
        palette_lost = 1;
    }
    drain_write_buffer();
    LCD_BASE = frame_phys[k];
    next_frame = (k + 1) % FRAMES;
    lcd_arrive(k);
    LCD_CONTROL = (LCD_CONTROL & ~0xEu) | ((depth == 8 ? 3u : 6u) << 1);
    lcd_depth = depth;
}

uint8_t *plat_frame_begin8(uint32_t look, int *buffer, int *lost)
{
    lcd_set_depth(8);
    int k = next_frame;
    lcd_leave(k);
    if (!frame_fresh[k] || frame_look[k] != look || frame_depth[k] != 8) {
        memset(frame[k], 0, PIXELS);
        frame_fresh[k] = 1;
        frame_look[k] = look;
        frame_depth[k] = 8;
    }
    drawing = frame[k];
    drawing_depth = 8;
    *buffer = k;
    *lost = palette_lost;
    palette_lost = 0;
    return (uint8_t *) drawing;
}

uint16_t *plat_frame_begin(uint32_t look)
{
    lcd_set_depth(16);
    int k = next_frame;
    if (output != OUT_BLIT) lcd_leave(k);
    if (!frame_fresh[k] || frame_look[k] != look || frame_depth[k] != 16) {
        memset(frame[k], 0, PIXELS * 2);
        frame_fresh[k] = 1;
        frame_look[k] = look;
        frame_depth[k] = 16;
    }
    drawing = frame[k];
    drawing_depth = 16;
    return drawing;
}

void plat_frame_overlay(const uint16_t *screen, int x, int y, int w, int h)
{
    if (!drawing) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > PLAT_W) w = PLAT_W - x;
    if (y + h > PLAT_H) h = PLAT_H - y;
    if (w <= 0 || h <= 0) return;
    if (drawing_depth == 8) {
        /* a byte a pixel: the grey its green is nearest (what is laid over is white, black and between) */
        for (int j = 0; j < h; j++) {
            const uint16_t *s = screen + (y + j) * PLAT_W + x;
            uint8_t *d = (uint8_t *) drawing + (y + j) * PLAT_W + x;
            for (int i = 0; i < w; i++) d[i] = (uint8_t) (PLAT_GRAY_FIRST + ((s[i] >> 7) & 15));
        }
        return;
    }
    if (output == PLAT_PORTRAIT) {
        for (int j = 0; j < h; j++) {
            const uint16_t *s = screen + (y + j) * PLAT_W + x;
            uint16_t *d = drawing + x * PLAT_H + (PLAT_H - 1 - (y + j));
            for (int i = 0; i < w; i++, d += PLAT_H) *d = s[i];
        }
    } else {
        for (int j = 0; j < h; j++)
            memcpy(drawing + (y + j) * PLAT_W + x, screen + (y + j) * PLAT_W + x, (size_t) w * 2);
    }
}

void plat_frame_black(int x, int y, int w, int h)
{
    if (!drawing) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > PLAT_W) w = PLAT_W - x;
    if (y + h > PLAT_H) h = PLAT_H - y;
    if (w <= 0 || h <= 0) return;
    if (drawing_depth == 8) {
        for (int j = 0; j < h; j++) memset((uint8_t *) drawing + (y + j) * PLAT_W + x, 0, (size_t) w);
        return;
    }
    if (output == PLAT_PORTRAIT) {
        for (int i = 0; i < w; i++)
            memset(drawing + (x + i) * PLAT_H + (PLAT_H - y - h), 0, (size_t) h * 2);
    } else {
        for (int j = 0; j < h; j++) memset(drawing + (y + j) * PLAT_W + x, 0, (size_t) w * 2);
    }
}

void plat_frame_present(void)
{
    if (!drawing) return;
    if (output == OUT_BLIT) {
        lcd_blit(drawing, SCR_320x240_565);   /* (it reads the buffer: this one is never shown from where it is) */
    } else {
        drain_write_buffer();
        LCD_BASE = frame_phys[next_frame];
        next_frame = (next_frame + 1) % FRAMES;
    }
    drawing = NULL;
}

void plat_present_screen(const uint16_t *screen)
{
    if (output == OUT_BLIT) {
        lcd_blit((void *) screen, SCR_320x240_565);
        return;
    }
    lcd_set_depth(16);
    int k = next_frame;
    lcd_leave(k);
    uint16_t *d = frame[k];
    frame_fresh[k] = 0;   /* a game's frame has to start from black again */
    if (output == PLAT_PORTRAIT) {
        /* in strips of 16 lines, whose pixels stay in the data cache while each column of them becomes 16
         * pixels in a row of the buffer (PocketSNES rotate.cpp) */
        for (int yb = 0; yb < PLAT_H; yb += 16) {
            const uint16_t *s = screen + yb * PLAT_W;
            uint32_t *row = (uint32_t *) (d + (PLAT_H - 16 - yb));
            for (int x = 0; x < PLAT_W; x++, s++, row += PLAT_H / 2)
                for (int i = 0; i < 8; i++)
                    row[i] = s[(15 - 2 * i) * PLAT_W] | ((uint32_t) s[(14 - 2 * i) * PLAT_W] << 16);
        }
    } else
        memcpy(d, screen, PIXELS * 2);
    drain_write_buffer();
    LCD_BASE = frame_phys[k];
    next_frame = (k + 1) % FRAMES;
    drawing = NULL;
}
