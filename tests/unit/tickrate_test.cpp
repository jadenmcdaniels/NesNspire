// The clock's speed (src/ndless/tickrate.cpp): tick_rate_assume, the real-time clock's check after it, and an
// older CX's timer rules (gpSP 2.0's, for a CX CAS whose first timer block doesn't run).
// unit-sources: src/ndless/tickrate.cpp
#include "unit.h"
#include "ndless/tickrate.h"

#define HZ 32768u

// a timer counting 'hz' a second from 'raw0', read every 1/1000 s for 'ms' ms, its ticks given back from second
// 'sec0' of the real-time clock: the last tick
static uint32_t run(uint32_t *raw, uint32_t hz, uint32_t ms, uint32_t *t_ms)
{
    uint32_t ticks = 0;
    for (uint32_t i = 0; i < ms; i++) {
        (*t_ms)++;
        *raw = (uint32_t) ((uint64_t) *t_ms * hz / 1000);
        ticks = tick_rate_ticks(*raw, *t_ms / 1000);
    }
    return ticks;
}

int main(void)
{
    // the CX's clock word as the OS has it (gpSP's tests: 132 MHz, the bus at 66): the CPU's MHz and the APB's Hz
    const uint32_t cx132 = 22u << 15 | 1u << 21 | 1u << 12 | 1u << 1;
    CHECK_EQ(cx_cpu_mhz(cx132), 132u);
    CHECK_EQ(cx_apb_hz(cx132), 33000000u);
    CHECK_EQ(cx_cpu_mhz(0x0030A002u), 198u);   // nLaunchy's: 198 MHz, bus 66
    CHECK_EQ(cx_cpu_mhz(0x100u | cx132), 0u);   // 48 MHz base: not an older CX's setting
    CHECK_EQ(cx_cpu_mhz(0), 0u);
    CHECK_EQ(cx_apb_hz(0), 0u);

    // the first timer's 32 kHz select: a power of two of 32768 to 3%; others any speed from 1 kHz to 100 MHz
    CHECK_EQ(cx_timer_rate(32768, 0), 32768u);
    CHECK_EQ(cx_timer_rate(33500, 0), 33500u);
    CHECK_EQ(cx_timer_rate(8192, 0), 8192u);
    CHECK_EQ(cx_timer_rate(40000, 0), 0u);
    CHECK_EQ(cx_timer_rate(33000000, 0), 0u);
    CHECK_EQ(cx_timer_rate(33000000, 1), 33000000u);
    CHECK_EQ(cx_timer_rate(500, 1), 0u);

    // the fast timer: the bus's clock by its prescale when the CPU's timing is within a factor of two of it
    CHECK_EQ(cx_fast_timer_hz(85955, 30000000, 8), 117187u);   // gpSP's CX CAS log
    CHECK_EQ(cx_fast_timer_hz(40000, 30000000, 8), 40000u);     // too far: the timing stays
    CHECK_EQ(cx_fast_timer_hz(85955, 0, 8), 85955u);            // bus not known
    CHECK_EQ(cx_fast_timer_hz(1900000, 30000000, 4), 1875000u);

    // a count at 117187 a second assumed so: the ticks go at 32768 a second from where they were, no jump
    {
        uint32_t raw = 0, t = 0;
        tick_rate_start(HZ);
        uint32_t before = run(&raw, 117187, 100, &t);
        CHECK_EQ(before, raw);   // nothing known yet: the readings
        tick_rate_assume(raw, 117187);
        uint32_t at = tick_rate_ticks(raw, t / 1000);
        CHECK_EQ(at, before);
        uint32_t later = run(&raw, 117187, 1000, &t);
        CHECK(later - at > HZ * 99 / 100 && later - at < HZ * 101 / 100);
    }

    // assumed wrong (the CPU's timing: 85955), then the real-time clock's check puts it right, without a jump
    {
        uint32_t raw = 0, t = 0;
        tick_rate_start(HZ);
        run(&raw, 116948, 50, &t);
        tick_rate_assume(raw, 85955);
        uint32_t last = tick_rate_ticks(raw, t / 1000), most = 0;
        for (int i = 0; i < 9000; i++) {
            uint32_t now = run(&raw, 116948, 1, &t);
            if (now - last > most) most = now - last;
            last = now;
        }
        CHECK(tick_rate_checked());
        CHECK(most < 60);   // a ms is 33 ticks (45 at the wrong speed): never a jump
        uint32_t a = last, b = run(&raw, 116948, 1000, &t);
        CHECK(b - a > HZ * 99 / 100 && b - a < HZ * 101 / 100);
    }

    // within 5%: the readings as they are
    {
        uint32_t raw = 0, t = 0;
        tick_rate_start(HZ);
        run(&raw, 33000, 10, &t);
        tick_rate_assume(raw, 33000);
        CHECK_EQ(run(&raw, 33000, 10, &t), raw);
    }
    // nothing known (0): nothing changes
    {
        uint32_t raw = 0, t = 0;
        tick_rate_start(HZ);
        run(&raw, HZ, 10, &t);
        tick_rate_assume(raw, 0);
        CHECK_EQ(run(&raw, HZ, 10, &t), raw);
    }
    // a timer at 32768 checked by the real-time clock: not corrected
    {
        uint32_t raw = 0, t = 0;
        tick_rate_start(HZ);
        run(&raw, HZ, 9000, &t);
        CHECK(tick_rate_checked());
        CHECK_EQ(tick_rate_ticks(raw, t / 1000), raw);
    }
    // the old case (pocketsnes-nspire#13): a timer at a quarter speed, found by the real-time clock alone
    {
        uint32_t raw = 0, t = 0;
        tick_rate_start(HZ);
        run(&raw, 8192, 9000, &t);
        CHECK(tick_rate_checked());
        uint32_t a = tick_rate_ticks(raw, t / 1000), b = run(&raw, 8192, 1000, &t);
        CHECK(b - a > HZ * 99 / 100 && b - a < HZ * 101 / 100);
    }
    return unit_done();
}
