#include "vice.h"

#ifdef HAVE_EXSID

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "c64/c64.h"
#include "lib/libexsid/exSID.h"
#include "exsid.h"
#include "maincpu.h"
#include "resources.h"
#include "sid.h"
#include "sound.h"
#include "types.h"
#include "vsync.h"

static void *exsid = NULL;
static bool atexit_registered = false;
static bool clock_overridden = false;
static bool is_open = false;
static bool skip_delays = false;
static bool chip_is_8580[SID_ENGINE_EXSID_NUM_SIDS] = { false, true };
static uint8_t sid_buf[0x20 * SID_ENGINE_EXSID_NUM_SIDS];
static int chip_count = -1;
static int cur_chip = -1;
static int cur_clk = -1;
static long orig_cycles_per_rfsh = 0L;
static long orig_cycles_per_sec = 0L;
static long overridden_cycles_per_sec = 0L;
static CLOCK last_clk = 0;

static uint_fast32_t get_cycles(void)
{
    const CLOCK now = maincpu_clk;
    uint_fast32_t delta = (now > last_clk) ? (uint_fast32_t)(now - last_clk) : 0U;

    last_clk = now;
    if (delta > 2000000) {
        delta = 2000000;
    }

    return delta;
}

static int get_chip_count(void)
{
    if (chip_count < 0) {
        const char fw_ver = (char)(exSID_hwversion(exsid) >> 8);
        switch (fw_ver) {
            case '\xff':
                chip_count = 0;
                break;
            case 'S':
                exSID_chipselect(exsid, XS_CS_CHIP1);
                chip_count = 1;
                break;
            default:
                exSID_chipselect(exsid, XS_CS_BOTH);
                chip_count = SID_ENGINE_EXSID_NUM_SIDS;
                break;
        }
    }

    return chip_count;
}

static bool select_chip(const int chipno)
{
    if (chipno >= get_chip_count()) {
        return false;
    }
    if (chip_count == 1) {
        if (cur_chip < 0) {
            cur_chip = chipno;
        }
        return (chipno == cur_chip);
    }
    if (cur_chip < 0) {
        cur_chip = chipno;
    } else if (chipno != cur_chip) {
        exSID_chipselect(exsid, chipno);
        cur_chip = chipno;
    }
    return true;
}

static void apply_models(void)
{
    if (!is_open || !exsid) {
        return;
    }
    if (!chip_is_8580[0] && chip_is_8580[1]) {
        exSID_audio_op(exsid, XS_AU_6581_8580);
    } else if (chip_is_8580[0] && !chip_is_8580[1]) {
        exSID_audio_op(exsid, XS_AU_8580_6581);
    } else if (chip_is_8580[0] && chip_is_8580[1]) {
        exSID_audio_op(exsid, XS_AU_8580_8580);
    } else {
        exSID_audio_op(exsid, XS_AU_6581_6581);
    }
}

static inline void check_warp_enter(void)
{
    if (vsync_get_warp_mode() && !skip_delays) {
        exSID_set_warp(exsid, 1);
        skip_delays = true;
    }
}

static inline void check_warp_exit(void)
{
    if (!vsync_get_warp_mode() && skip_delays) {
        exSID_set_warp(exsid, 0);
        skip_delays = false;
    }
}

bool exsid_open()
{
    if (!atexit_registered) {
        atexit(exsid_close);
        atexit_registered = true;
    }
    if (is_open) {
        exsid_set_machine_parameter(0L);
        return true;
    }
    if (!exsid) {
        exsid = exSID_new();
        if (!exsid) {
            return false;
        }
    }
    if (exSID_init(exsid) != 0) {
        exSID_free(exsid);
        exsid = NULL;
        return false;
    }

    is_open = true;
    last_clk = maincpu_clk;
    skip_delays = false;
    cur_chip = -1;
    chip_count = -1;
    apply_models();
    exsid_set_machine_parameter(0L);
    memset(sid_buf, 0, sizeof(sid_buf));
    exSID_delay(exsid, XS_START_DELAY);
    return true;
}

void exsid_close(void)
{
    if (!is_open || !exsid) {
        return;
    }
    if (skip_delays) {
        exSID_set_warp(exsid, 0);
        skip_delays = false;
    }
    exSID_exit(exsid);
    exSID_free(exsid);
    exsid = NULL;
    is_open = false;
    cur_chip = -1;
    chip_count = -1;
    cur_clk = -1;
    overridden_cycles_per_sec = 0L;
    if (clock_overridden && (orig_cycles_per_sec > 0L) && (orig_cycles_per_rfsh > 0L)) {
        vsync_set_machine_parameter((double)orig_cycles_per_sec
            / (double)orig_cycles_per_rfsh, orig_cycles_per_sec);
        sound_set_machine_parameter(orig_cycles_per_sec, orig_cycles_per_rfsh);
        clock_overridden = false;
    }
    orig_cycles_per_rfsh = 0L;
}

void exsid_flush(void)
{
    if (!is_open || !exsid) {
        return;
    }
    exSID_delay(exsid, get_cycles());
}

void exsid_reset(void)
{
    if (!is_open || !exsid) {
        return;
    }
    last_clk = maincpu_clk;
    exSID_reset(exsid);
    exSID_delay(exsid, XS_START_DELAY);
}

int exsid_read(uint16_t addr, int chipno)
{
    if (!is_open || !exsid || (chipno >= SID_ENGINE_EXSID_NUM_SIDS)) {
        return 0;
    }
    addr &= 0x1f;
    uint8_t val = 0;
    check_warp_enter();
    if ((addr > 0x18) && select_chip(chipno)
        && (exSID_clkdread(exsid, get_cycles(), (uint_least8_t)addr, &val) == 0)) {
        sid_buf[(cur_chip * 0x20) + addr] = val;
    } else {
        exSID_delay(exsid, get_cycles());
        val = sid_buf[(cur_chip * 0x20) + addr];
    }
    check_warp_exit();
    return val;
}

void exsid_store(uint16_t addr, uint8_t val, int chipno)
{
    addr &= 0x1f;
    if (!is_open || !exsid) {
        if (chipno < SID_ENGINE_EXSID_NUM_SIDS) {
            sid_buf[addr + (chipno * 0x20)] = val;
        }
        return;
    }
    check_warp_enter();
    if (!((addr <= 0x18) && select_chip(chipno)
        && (exSID_clkdwrite(exsid, get_cycles(), (uint_least8_t)addr, val) == 0))) {
        exSID_delay(exsid, get_cycles());
    }
    sid_buf[addr + (chipno * 0x20)] = val;
    check_warp_exit();
}

void exsid_set_chip_model(int chipno, int model)
{
    if (chipno >= get_chip_count()) {
        return;
    }
    chip_is_8580[chipno] = (model == SID_MODEL_8580) || (model == SID_MODEL_8580D);
    apply_models();
}

void exsid_set_machine_parameter(long cycles_per_sec)
{
    if (cycles_per_sec < 0L) {
        return;
    }

    if ((cycles_per_sec > 0L) && !(clock_overridden
        && (cycles_per_sec == overridden_cycles_per_sec))) {
        orig_cycles_per_sec = cycles_per_sec;
        orig_cycles_per_rfsh = 0L;
    }

    if (!exsid || orig_cycles_per_sec <= 0L) {
        return;
    }

    if (orig_cycles_per_rfsh <= 0L) {
        const double rfsh = vsync_get_refresh_frequency();
        if (rfsh <= .0) {
            return;
        }
        orig_cycles_per_rfsh = (long)((double)orig_cycles_per_sec / rfsh + .5);
    }

    int target_clk, hw_rate;
    if (exSID_hwmodel(exsid) == XS_MD_PLUS) {
        // The exSID+ allows for three different clocks; 1MHz, "PAL" and "NTSC".
        // Pick the one that is closest, given the in parameter.
        if (orig_cycles_per_sec < (1000000L + C64_PAL_CYCLES_PER_SEC) / 2L) {
            target_clk = XS_CL_PAL;
            hw_rate = C64_PAL_CYCLES_PER_SEC;
        } else if (orig_cycles_per_sec < (1000000L + C64_NTSC_CYCLES_PER_SEC) / 2L) {
            target_clk = XS_CL_1MHZ;
            hw_rate = 1000000;
        } else {
            target_clk = XS_CL_NTSC;
            hw_rate = C64_NTSC_CYCLES_PER_SEC;
        }

        if (target_clk != cur_clk) {
            exSID_clockselect(exsid, target_clk);
            cur_clk = target_clk;
        }
    } else {
        // The standard exSID is locked to locked 1MHz. Run the emulator
        // at this speed to get "perfect" SID playback.
        hw_rate = 1000000;
    }

    overridden_cycles_per_sec = (long)hw_rate;
    vsync_set_machine_parameter((double)hw_rate / (double)orig_cycles_per_rfsh, overridden_cycles_per_sec);
    sound_set_machine_parameter(overridden_cycles_per_sec, orig_cycles_per_rfsh);
    clock_overridden = true;
}

void exsid_state_read(int chipno, struct sid_exsid_snapshot_state_s *sid_state)
{
    if (!sid_state || (chipno >= get_chip_count())) {
        return;
    }
    memcpy(sid_state->regs, sid_buf + (chipno * 0x20), 0x20);
}

void exsid_state_write(int chipno, struct sid_exsid_snapshot_state_s *sid_state)
{
    if (!is_open || !exsid || !sid_state || (chipno >= get_chip_count())) {
        return;
    }
    memcpy(sid_buf + (chipno * 0x20), sid_state->regs, 0x20);
    for (uint16_t addr = 0; addr <= 0x18; addr++) {
        exsid_store(addr, sid_state->regs[addr], chipno);
    }
}

bool exsid_enabled(void)
{
    int engine = -1;
    return (resources_get_int("SidEngine", &engine) == 0) && (engine == SID_ENGINE_EXSID);
}

bool exsid_available(void)
{
    return (is_open && exsid) || (exSID_available() == 0);
}

#endif