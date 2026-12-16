// main.cpp - bare-metal closed loop on the D8 IP: is the 31.25 us deadline held?
//
// Boots from SD, runs, writes the results back to the SD card and prints the
// summary on the USB serial port (115200 8N1). No operating system, no PYNQ.
//
//   1. Reference: closed loop with P2's kernel on the ARM (architecture A), 8 joints.
//   2. Closed loop with the D8 IP for 1..8 joints, first with strongly ordered
//      register writes and then with posted (device) writes.
//   3. Every D8 run must match the reference bit for bit, in every step.
//
// The control step that is held against the deadline covers everything a real
// controller does in one period: prepare the inputs (including sin/cos of the
// rotor angle), write them, run D8, read the decisions back. The simulated motor
// is not part of it: a real motor takes no CPU time.
//
// cl_loop.cpp, cl_sw.cpp, motor.c and fcs_mpc.cpp are the files used on the PYNQ.
//
// Host code drafted with AI assistance (Claude) - disclose in the report.

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "ff.h"
#include "xil_cache.h"
#include "cl.h"
#include "cl_bare.h"

extern "C" void outbyte(char c);

static constexpr uint32_t D8_BASE  = 0x40000000u;
static constexpr int      N_STEPS  = 4800;        // 150 ms at 32 kHz
static constexpr int      WARMUP   = 200;         // unrecorded steps before each run
static constexpr int      J        = CL_MAX_JOINTS;
static constexpr double   DEADLINE_US    = 31.25;
static constexpr uint32_t DEADLINE_TICKS = 10156; // 31.25 us = 10156.25 ticks

static float    log_sw[N_STEPS * J * CL_LOG_FIELDS];
static float    log_hw[N_STEPS * J * CL_LOG_FIELDS];
static uint32_t tim_sw[N_STEPS * CL_TIMING_FIELDS];
static uint32_t tim_hw[2][J][N_STEPS * CL_TIMING_FIELDS];
static uint32_t sorted[N_STEPS];

static char   report[16384] __attribute__((aligned(32)));
static size_t report_len = 0;

// Print to the serial port and keep a copy for SUMMARY.TXT
static void say(const char *fmt, ...)
{
    char line[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    for (const char *p = line; *p; ++p) {
        if (*p == '\n') outbyte('\r');
        outbyte(*p);
        if (report_len < sizeof report) report[report_len++] = *p;
    }
}

// cl_run timing fields: prepare, write, start_done, read, plant, total, param_write.
// cl_run stamps the end of the controller call where "plant" begins, so
// total - plant runs from the first input to the last value read back.
enum { PREPARE, WRITE, START_DONE, READ, PLANT, TOTAL, PARAM_WRITE, CONTROL };

static uint32_t field(const uint32_t *t, int f)
{
    return f == CONTROL ? t[TOTAL] - t[PLANT] : t[f];
}

struct Stats { double median, max; int missed; };

static Stats stats(const uint32_t *tim, int f)
{
    int missed = 0;
    for (int s = 0; s < N_STEPS; ++s) {
        sorted[s] = field(tim + s * CL_TIMING_FIELDS, f);
        if (sorted[s] > DEADLINE_TICKS) ++missed;
    }
    std::sort(sorted, sorted + N_STEPS);
    const double us = 1e6 / CL_TIMER_HZ;
    return {sorted[N_STEPS / 2 - 1] * us, sorted[N_STEPS - 1] * us, missed};
}

// First step where joint j of the n-joint log differs from the reference, or -1
static int first_mismatch(int n)
{
    for (int s = 0; s < N_STEPS; ++s)
        for (int j = 0; j < n; ++j)
            if (std::memcmp(&log_hw[(s * n + j) * CL_LOG_FIELDS],
                            &log_sw[(s * J + j) * CL_LOG_FIELDS],
                            CL_LOG_FIELDS * sizeof(float)) != 0)
                return s;
    return -1;
}

[[maybe_unused]] static void check(const char *name, uint32_t addr, uint32_t mask, uint32_t want)
{
    const uint32_t v = *(volatile uint32_t *)(uintptr_t)addr;
    if ((v & mask) != want)
        say("WARNING: %s register reads 0x%08lx, times may be scaled wrongly\n", name, (unsigned long)v);
}

// ---------------------------------------------------------------------------
// SD card output
// ---------------------------------------------------------------------------
static FATFS fs;
static FIL   file;
static char  out[32768] __attribute__((aligned(32)));
static UINT  out_len;
static bool  out_ok;

// The SD controller's DMA drops the low address bits, so data must leave an
// aligned buffer in whole 512-byte sectors. Only the end of a file may be shorter.
static void flush_out(bool last)
{
    const UINT len = last ? out_len : out_len & ~511u;
    UINT done = 0;
    if (len && (f_write(&file, out, len, &done) != FR_OK || done != len)) out_ok = false;
    std::memmove(out, out + len, out_len - len);
    out_len -= len;
}

static void put(const char *fmt, ...)
{
    if (out_len > sizeof out - 256) flush_out(false);
    va_list ap;
    va_start(ap, fmt);
    out_len += vsnprintf(out + out_len, 256, fmt, ap);
    va_end(ap);
}

static bool open_out(const char *name)
{
    out_len = 0;
    out_ok = f_open(&file, name, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
    return out_ok;
}

static bool close_out()
{
    flush_out(true);
    if (f_close(&file) != FR_OK) out_ok = false;
    return out_ok;
}

static bool write_results()
{
    if (f_mount(&fs, "0:/", 1) != FR_OK) return false;

    // Ticks at 325 MHz. One row per control step of every run.
    if (!open_out("0:/TIMING.CSV")) return false;
    put("writes,joints,step,prepare,write,start_done,read,control,plant,param_write\n");
    for (int m = -1; m < 2; ++m)
        for (int n = (m < 0 ? J : 1); n <= J; ++n)
            for (int s = 0; s < N_STEPS; ++s) {
                const uint32_t *t = (m < 0 ? tim_sw : tim_hw[m][n - 1]) + s * CL_TIMING_FIELDS;
                put("%s,%d,%d,%lu,%lu,%lu,%lu,%lu,%lu,%lu\n",
                    m < 0 ? "arm" : m ? "posted" : "ordered", n, s,
                    (unsigned long)t[PREPARE], (unsigned long)t[WRITE],
                    (unsigned long)t[START_DONE], (unsigned long)t[READ],
                    (unsigned long)field(t, CONTROL), (unsigned long)t[PLANT],
                    (unsigned long)t[PARAM_WRITE]);
            }
    if (!close_out()) return false;

    // Trajectories of the last run: eight joints on D8 with posted writes
    if (!open_out("0:/MOTORS.CSV")) return false;
    put("step,joint,we,id,iq,idx,cost\n");
    for (int s = 0; s < N_STEPS; ++s)
        for (int j = 0; j < J; ++j) {
            const float *l = &log_hw[(s * J + j) * CL_LOG_FIELDS];
            put("%d,%d,%.6g,%.6g,%.6g,%d,%.6g\n", s, j, l[0], l[1], l[2], (int)l[3], l[4]);
        }
    return close_out();
}

static void speed_row(const char *when, int step)
{
    say("  %-22s", when);
    for (int j = 0; j < J; ++j) say(" %7.1f", log_hw[(step * J + j) * CL_LOG_FIELDS]);
    say("\n");
}

int main()
{
    say("\n\nD8 closed loop, bare metal. Built " __DATE__ " " __TIME__ "\n");
    say("%d steps per run at 32 kHz, deadline %.2f us\n\n", N_STEPS, DEADLINE_US);
#ifdef CL_MOCK_IP
    say("*** EMULATOR TEST BUILD: software model instead of the D8 IP ***\n\n");
#else
    check("ARM PLL",      0xF8000100u, 0x0007F011u, 0x0001A000u);
    check("ARM clock",    0xF8000120u, 0x00003F30u, 0x00000200u);
    check("FCLK0",        0xF8000170u, 0x03F03F30u, 0x00200500u);
    check("global timer", 0xF8F00208u, 0x0000FF01u, 0x00000001u);
#endif

    say("Reference on the ARM (architecture A, 8 joints) ...\n");
    int rc = cl_run(CL_BACKEND_SW, J, N_STEPS, 0, log_sw, tim_sw);
    if (rc) { say("FAILED: reference returned %d\n", rc); for (;;) ; }
    Stats a = stats(tim_sw, CONTROL);
    say("  control step median %.2f us, max %.2f us\n\n", a.median, a.max);

    int held[2] = {0, 0};
    bool all_match = true;
    for (int m = 0; m < 2; ++m) {
        hw_set_posted_writes(D8_BASE, m);
        say("D8, %s register writes                (times in us)\n", m ? "posted" : "strongly ordered");
        say("joints prepare  write  D8 run   read | control: median     max  missed  vs ARM\n");
        bool streak = true;
        for (int n = 1; n <= J; ++n) {
            uint32_t *tim = tim_hw[m][n - 1];
            rc = cl_run(CL_BACKEND_HW, n, WARMUP, D8_BASE, log_hw, tim);
            if (!rc) rc = cl_run(CL_BACKEND_HW, n, N_STEPS, D8_BASE, log_hw, tim);
            if (rc) {
                say("%6d FAILED with code %d (-23 IP not idle, -30 no AP_DONE)\n", n, rc);
                all_match = streak = false;
                continue;
            }
            const Stats c = stats(tim, CONTROL);
            const int bad = first_mismatch(n);
            say("%6d %7.2f %6.2f %7.2f %6.2f | %15.2f %7.2f %7d  ", n,
                stats(tim, PREPARE).median, stats(tim, WRITE).median,
                stats(tim, START_DONE).median, stats(tim, READ).median,
                c.median, c.max, c.missed);
            if (bad < 0) say("exact\n"); else { say("DIFFERS from step %d\n", bad); all_match = false; }
            if (c.missed || bad >= 0) streak = false;
            if (streak) held[m] = n;
        }
        // The load step at 50 ms rewrites all parameters in the same period
        const uint32_t *t8 = tim_hw[m][J - 1];
        for (int s = 1; s < N_STEPS; ++s) {
            const uint32_t *t = t8 + s * CL_TIMING_FIELDS;
            if (t[PARAM_WRITE])
                say("Load change, 8 joints (step %d): %.2f us extra to rewrite the parameters, not in the table\n",
                    s, t[PARAM_WRITE] * 1e6 / CL_TIMER_HZ);
        }
        say("\n");
    }

    say("Speed of each joint in rad/s (8 joints, posted writes)\n");
    say("  joint                 ");
    for (int j = 0; j < J; ++j) say(" %7d", j);
    say("\n  target before 100 ms  ");
    for (int j = 0; j < J; ++j) say(" %7.1f", 500.0 * (1.0 - 0.08 * j));
    say("\n");
    speed_row("at 50 ms, no load",  N_STEPS / 3 - 1);
    speed_row("at 100 ms, loaded",  2 * N_STEPS / 3 - 1);
    say("  target after 100 ms   ");
    for (int j = 0; j < J; ++j) say(" %7.1f", -300.0 * (1.0 - 0.08 * j));
    say("\n");
    speed_row("at 150 ms, reversed", N_STEPS - 1);

    say("\nRESULT\n");
    say("  Decisions identical to the ARM reference: %s\n", all_match ? "yes, every step" : "NO");
    for (int m = 0; m < 2; ++m)
        say("  %-16s writes: deadline held in every step for up to %d joint(s)\n",
            m ? "posted" : "strongly ordered", held[m]);

    say("\nWriting TIMING.CSV, MOTORS.CSV and SUMMARY.TXT to the SD card ...\n");
    bool ok = write_results() && open_out("0:/SUMMARY.TXT");
    if (ok) {
        UINT done = 0;
        ok = f_write(&file, report, report_len, &done) == FR_OK && done == report_len;
        if (f_close(&file) != FR_OK) ok = false;
    }
    say(ok ? "Saved. It is safe to power off.\n" : "ERROR: could not write to the SD card. Copy the text above.\n");
    say("DONE\n");
    for (;;) __asm__ volatile ("wfi");
}
