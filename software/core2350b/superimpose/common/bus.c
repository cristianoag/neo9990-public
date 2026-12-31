/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * bus.c - Superimpose firmware MSX bus engine (core1 side).
 *
 * Two independent paths:
 *
 * V9990 (answered, ports 60h-6Fh) - same as the V9990 firmware
 *   MSX write : PIO0 monitor -> DMA ring -> core1 -> v9990_write_port()
 *   MSX read  : the monitor decodes the cycle and pulls /WAIT and /BUSDIR low;
 *               the read machine fetches the answer byte out of read_table[]
 *               with a pair of DMA channels and drives D0-D7 on its own. core1
 *               only keeps read_table[] current and applies the side effects
 *               of the read once the byte has been taken.
 *
 * 9918 (listened to, ports 98h-9Bh) - new
 *   MSX read or write : PIO1 neo_snoop -> second DMA ring -> core1 ->
 *               t9918_snoop_read() / t9918_snoop_write()
 *   Nothing is driven: the host's own VDP answers. The shadow VRAM and
 *   registers are rebuilt from what goes by, and rendered under the V9990.
 *
 * The port decodes live in the PIO (see bus.pio): a single 6-bit compare of
 * A7-A4, /M1 and /IORQ replaces the decoder chip of earlier designs.
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/dma.h"
#include "hardware/pio.h"
#include "hardware/structs/sio.h"
#include "hardware/timer.h"
#include "board_pins.h"
#include "bus.h"
#include "raster_sync.h"
#include "bus.pio.h"
#include "dvi_out.h"
#include "t9918.h"
#include "v9958.h"
#include "v9990.h"

static_assert(PIN_IORQ == neo_bus_monitor_PIN_IORQ, "bus.pio PIN_IORQ mismatch");
static_assert(PIN_IORQ == neo_bus_read_PIN_IORQ, "bus.pio PIN_IORQ mismatch");
static_assert(PIN_IORQ == neo_snoop_PIN_IORQ, "bus.pio PIN_IORQ mismatch");
static_assert(PIN_IORQ == PIN_A4 + 5 && PIN_M1 == PIN_A4 + 4, "decode field is A4 A5 A6 A7 /M1 /IORQ");
static_assert(PIN_D0 == PIN_A0 + 4, "data bus must follow A0-A3");
static_assert(PIN_BUSDIR == PIN_WAIT + 1, "/WAIT and /BUSDIR are the set pins");

#define RING_BITS   12                          /* 4KB = 1024 events */
#define RING_WORDS  ((1u << RING_BITS) / 4u)
/* The snoop ring is deeper: while the MSX2 shadow runs a command, the events
 * that would disturb it wait here (see snoop_drain). */
#define SNOOP_RING_BITS  14                     /* 16KB = 4096 events */
#define SNOOP_RING_WORDS ((1u << SNOOP_RING_BITS) / 4u)

/* Bus event = snapshot of GP0-GP31 taken by the monitor */
#define EV_PORT(ev)     ((ev) & 0x0Fu)
#define EV_DATA(ev)     (((ev) >> 4) & 0xFFu)
#define EV_IS_READ(ev)  (!((ev) & (1u << PIN_RD)))

/* The snoop block is 90h-9Fh. An MSX1 VDP answers at 98h-9Bh with A1 ignored
 * (9Ah/9Bh mirror 98h/99h); a V9938/V9958 uses 98h data, 99h control/status,
 * 9Ah palette and 9Bh indirect register. */
#define VDP_NIBBLE_FIRST 8u
#define VDP_NIBBLE_LAST  11u

#define V9990_CMD_SLICE 4u                      /* command engine units per loop pass */
#define V9990_CMD_FAST_SLICE 1024u              /* fast paths: they yield on bus events */
#define M2_CMD_SLICE    1024u                   /* MSX2 shadow engine clocks per loop pass */
#define M2_HOLD_MAX_US  100000u                 /* never hold an event longer than this */

static uint32_t ring[RING_WORDS] __attribute__((aligned(1u << RING_BITS)));
static uint32_t snoop_ring[SNOOP_RING_WORDS] __attribute__((aligned(1u << SNOOP_RING_BITS)));
static volatile uint32_t read_table[16] __attribute__((aligned(64)));

/* Diagnostics, written by core1 and read by bus_print_stats() on core0. */
static volatile struct {
    uint32_t loops;            /* core1 heartbeat */
    uint32_t events;
    uint32_t max_backlog;      /* ring words waiting at once (overrun at RING_WORDS) */
    uint32_t max_loop_us;      /* longest core1 loop pass */
    uint32_t writes[16], reads[16];
    uint32_t last_ev[8];       /* last events, newest at last_pos - 1 */
    uint32_t last_pos;
    uint32_t resets;
    uint32_t fault_pc, fault_lr, fault_core;
    uint32_t cmd_us, cmd_slices;   /* time in the command engine while busy */
    uint32_t max_cmd_us, max_event_us;   /* longest command slice / bus event handling */
    uint32_t read_timeouts;    /* ordered reads the read SM did not take */
    /* host VDP snoop */
    uint32_t snoop_events, snoop_ignored, snoop_max_backlog;
    uint32_t snoop_writes[16], snoop_reads[16];
    uint32_t snoop_last[8];
    uint32_t snoop_last_pos;
    /* MSX2 shadow command engine */
    uint32_t m2_cmd_us, m2_cmd_slices, m2_max_slice_us;
    uint32_t m2_holds, m2_hold_timeouts;
    uint32_t m2_cmd_started;       /* R#46 writes that started a command */
    uint32_t m2_cmd_total_us;      /* summed command durations */
    uint32_t m2_cmd_max_us;        /* longest command */
    /* host /INT (frame interrupt of the host VDP), seen while we do not drive it */
    uint32_t int_edges, int_frames, int_period_min, int_period_max;
    uint64_t int_period_sum;
    uint32_t int_last_us;
} stats;

static v9990_t *v9990;
static t9918_t *t9918;
static v9958_t *msx2;
static volatile uint8_t host_mode;              /* 0 auto, 1 9918, 2 MSX2 */
static volatile bool host_seen_msx2;            /* the host wrote port 9Ah or 9Bh */
static PIO bus_pio, snoop_pio;
static uint sm_monitor, sm_read, sm_snoop;
static int dma_ring, dma_read_addr, dma_read_data, dma_snoop;

void bus_set_host(unsigned mode) { host_mode = (uint8_t)mode; }
bool bus_host_is_msx2(void) {
    return host_mode == 2u || (host_mode == 0u && host_seen_msx2);
}

/* /INT is open collector style: the output latch stays 0, the pin is an output
 * (low) while the interrupt is asserted and an input (released) otherwise. */
static inline void __not_in_flash_func(int_assert)(bool on) {
    if (on) sio_hw->gpio_oe_set = 1u << PIN_INT;
    else    sio_hw->gpio_oe_clr = 1u << PIN_INT;
}

static void init_gpio(void) {
    const uint32_t oc_mask = (1u << PIN_WAIT) | (1u << PIN_BUSDIR);

    /* A0-A3, D0-D7: PIO controlled, inputs by default */
    for (uint pin = PIN_A0; pin < PIN_D0 + 8; pin++) {
        pio_gpio_init(bus_pio, pin);
        gpio_set_pulls(pin, false, false);
    }
    pio_sm_set_consecutive_pindirs(bus_pio, sm_read, PIN_A0, 12, false);

    /* decode field, /RD, /WR: plain inputs that the PIO reads */
    for (uint pin = PIN_A4; pin <= PIN_WR; pin++) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_IN);
        gpio_disable_pulls(pin);
    }
    gpio_init(PIN_RESET);
    gpio_set_dir(PIN_RESET, GPIO_IN);
    gpio_pull_up(PIN_RESET);

    /* /INT: SIO, output latch 0, released (input) */
    gpio_init(PIN_INT);
    gpio_put(PIN_INT, 0);
    gpio_set_dir(PIN_INT, GPIO_IN);
    gpio_disable_pulls(PIN_INT);

    /* /WAIT, /BUSDIR: PIO, output latch 0, released (input) */
    pio_sm_set_pins_with_mask(bus_pio, sm_read, 0, oc_mask);
    pio_sm_set_pindirs_with_mask(bus_pio, sm_read, 0, oc_mask);
    pio_gpio_init(bus_pio, PIN_WAIT);
    pio_gpio_init(bus_pio, PIN_BUSDIR);
    gpio_disable_pulls(PIN_WAIT);
    gpio_disable_pulls(PIN_BUSDIR);
}

static void init_monitor_sm(void) {
    uint offset = pio_add_program(bus_pio, &neo_bus_monitor_program);
    pio_sm_config c = neo_bus_monitor_program_get_default_config(offset);
    sm_config_set_in_pins(&c, PIN_A0);
    sm_config_set_in_shift(&c, false, false, 32);   /* shift left, no autopush */
    sm_config_set_out_shift(&c, true, false, 32);   /* shift right, no autopull */
    sm_config_set_jmp_pin(&c, PIN_RD);
    sm_config_set_set_pins(&c, PIN_WAIT, 2);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);
    pio_sm_init(bus_pio, sm_monitor, offset, &c);
    pio_sm_exec(bus_pio, sm_monitor, pio_encode_set(pio_y, DECODE_V9990));

    /* DMA: monitor RX FIFO -> ring buffer, forever */
    dma_channel_config dc = dma_channel_get_default_config(dma_ring);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_read_increment(&dc, false);
    channel_config_set_write_increment(&dc, true);
    channel_config_set_ring(&dc, true, RING_BITS);
    channel_config_set_dreq(&dc, pio_get_dreq(bus_pio, sm_monitor, false));
    dma_channel_configure(dma_ring, &dc, ring, &bus_pio->rxf[sm_monitor],
                          (DMA_CH0_TRANS_COUNT_MODE_VALUE_ENDLESS
                           << DMA_CH0_TRANS_COUNT_MODE_LSB) | 1u,
                          true);
}

static void init_read_sm(void) {
    uint offset = pio_add_program(bus_pio, &neo_bus_read_program);
    pio_sm_config c = neo_bus_read_program_get_default_config(offset);
    sm_config_set_in_pins(&c, PIN_A0);
    sm_config_set_out_pins(&c, PIN_D0, 8);
    sm_config_set_in_shift(&c, false, false, 32);   /* shift left */
    sm_config_set_out_shift(&c, true, false, 32);   /* shift right */
    sm_config_set_set_pins(&c, PIN_WAIT, 2);
    pio_sm_init(bus_pio, sm_read, offset, &c);

    /* X = table address >> 6 */
    pio_sm_put_blocking(bus_pio, sm_read, (uint32_t)(uintptr_t)read_table >> 6);
    pio_sm_exec(bus_pio, sm_read, pio_encode_pull(false, true));
    pio_sm_exec(bus_pio, sm_read, pio_encode_mov(pio_x, pio_osr));

    /* DMA 1: RX FIFO (response address) -> read_addr trigger of DMA 2 */
    dma_channel_config ca = dma_channel_get_default_config(dma_read_addr);
    channel_config_set_transfer_data_size(&ca, DMA_SIZE_32);
    channel_config_set_read_increment(&ca, false);
    channel_config_set_write_increment(&ca, false);
    channel_config_set_dreq(&ca, pio_get_dreq(bus_pio, sm_read, false));
    channel_config_set_high_priority(&ca, true);

    /* DMA 2: one word from the table -> TX FIFO */
    dma_channel_config cd = dma_channel_get_default_config(dma_read_data);
    channel_config_set_transfer_data_size(&cd, DMA_SIZE_32);
    channel_config_set_read_increment(&cd, false);
    channel_config_set_write_increment(&cd, false);
    channel_config_set_high_priority(&cd, true);
    dma_channel_configure(dma_read_data, &cd, &bus_pio->txf[sm_read],
                          read_table, 1, false);

    dma_channel_configure(dma_read_addr, &ca,
                          &dma_hw->ch[dma_read_data].al3_read_addr_trig,
                          &bus_pio->rxf[sm_read],
                          (DMA_CH0_TRANS_COUNT_MODE_VALUE_ENDLESS
                           << DMA_CH0_TRANS_COUNT_MODE_LSB) | 1u,
                          true);
}

/* PIO1: the passive 9918 monitor. It only reads GP0-GP27, which are already
 * inputs here, and owns no pin. */
static void init_snoop_sm(void) {
    uint offset = pio_add_program(snoop_pio, &neo_snoop_program);
    pio_sm_config c = neo_snoop_program_get_default_config(offset);
    sm_config_set_in_pins(&c, PIN_A0);
    sm_config_set_in_shift(&c, false, false, 32);
    sm_config_set_out_shift(&c, true, false, 32);
    sm_config_set_jmp_pin(&c, PIN_RD);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);
    pio_sm_init(snoop_pio, sm_snoop, offset, &c);
    pio_sm_exec(snoop_pio, sm_snoop, pio_encode_set(pio_y, DECODE_VDP_SNOOP));

    dma_channel_config dc = dma_channel_get_default_config(dma_snoop);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_read_increment(&dc, false);
    channel_config_set_write_increment(&dc, true);
    channel_config_set_ring(&dc, true, SNOOP_RING_BITS);
    channel_config_set_dreq(&dc, pio_get_dreq(snoop_pio, sm_snoop, false));
    dma_channel_configure(dma_snoop, &dc, snoop_ring, &snoop_pio->rxf[sm_snoop],
                          (DMA_CH0_TRANS_COUNT_MODE_VALUE_ENDLESS
                           << DMA_CH0_TRANS_COUNT_MODE_LSB) | 1u,
                          true);
}

static void __not_in_flash_func(refresh_vdp)(void) {
    for (uint port = 0; port < 8; port++)
        read_table[port] = v9990_peek_port(v9990, (uint8_t)port);
}

void bus_init(void *v9990_vdp, void *t9918_shadow, void *msx2_shadow) {
    v9990 = v9990_vdp;
    t9918 = t9918_shadow;
    msx2 = msx2_shadow;
    bus_pio = pio0;
    snoop_pio = pio1;
    sm_monitor = (uint)pio_claim_unused_sm(bus_pio, true);
    sm_read = (uint)pio_claim_unused_sm(bus_pio, true);
    sm_snoop = (uint)pio_claim_unused_sm(snoop_pio, true);
    dma_ring = dma_claim_unused_channel(true);
    dma_read_addr = dma_claim_unused_channel(true);
    dma_read_data = dma_claim_unused_channel(true);
    dma_snoop = dma_claim_unused_channel(true);

    for (uint port = 0; port < 16; port++) read_table[port] = 0xFF;
    refresh_vdp();
    v9990_cmd_watch = &dma_hw->ch[dma_ring].write_addr;
    v9958_cmd_watch = &dma_hw->ch[dma_ring].write_addr;

    init_gpio();
    init_monitor_sm();
    init_read_sm();
    init_snoop_sm();
    pio_set_sm_mask_enabled(bus_pio, (1u << sm_monitor) | (1u << sm_read), true);
    pio_set_sm_mask_enabled(snoop_pio, 1u << sm_snoop, true);
}

void __not_in_flash_func(bus_refresh_status)(void) {
    if (v9990)
        read_table[V9990_PORT_STATUS] = v9990_peek_port(v9990, V9990_PORT_STATUS);
}

static inline uint32_t __not_in_flash_func(ring_head)(void) {
    return ((dma_hw->ch[dma_ring].write_addr - (uintptr_t)ring) / 4u) & (RING_WORDS - 1u);
}

static inline uint32_t __not_in_flash_func(snoop_head)(void) {
    return ((dma_hw->ch[dma_snoop].write_addr - (uintptr_t)snoop_ring) / 4u) & (SNOOP_RING_WORDS - 1u);
}

/* Reads are answered in order. By the time core1 gets here the read machine
 * has been holding the Z80 on /WAIT, and every earlier access has been
 * applied and the table refreshed. Release the answer and wait until the byte
 * has actually been taken: only then may the side effects of this very read
 * (address counters, status flags) be applied. */
#define READ_IRQ_GO   4u
#define READ_IRQ_DONE 5u

static inline void __not_in_flash_func(ordered_read)(void) {
    bus_pio->irq_force = 1u << READ_IRQ_GO;
    uint32_t t0 = timer_hw->timerawl;
    while (!(bus_pio->irq & (1u << READ_IRQ_DONE))) {
        if (timer_hw->timerawl - t0 > 20u) {
            /* the read SM did not see this read */
            bus_pio->irq = 1u << READ_IRQ_GO;
            stats.read_timeouts++;
            return;
        }
    }
    bus_pio->irq = 1u << READ_IRQ_DONE;
}

static inline void __not_in_flash_func(stat_event)(uint32_t ev) {
    uint8_t port = (uint8_t)EV_PORT(ev);
    stats.events++;
    if (EV_IS_READ(ev)) stats.reads[port]++;
    else                stats.writes[port]++;
    stats.last_ev[stats.last_pos & 7u] = ev;
    stats.last_pos++;
}

static inline void __not_in_flash_func(stat_loop)(uint32_t head, uint32_t tail,
                                                  uint32_t *t0) {
    uint32_t backlog = (head - tail) & (RING_WORDS - 1u);
    if (backlog > stats.max_backlog) stats.max_backlog = backlog;
    uint32_t now = timer_hw->timerawl;
    if (now - *t0 > stats.max_loop_us) stats.max_loop_us = now - *t0;
    *t0 = now;
    stats.loops++;
}

/* ---- Raster log ----
 * The host draws with its registers changing along the frame: a program that
 * writes the scroll registers on every line, or the palette half way down the
 * picture, relies on the VDP's own raster. The shadow is not driven by that
 * raster, so every change to a register the renderer uses (R#0-R#13, R#18,
 * R#20-R#21, R#23, R#25-R#27) or to the palette is logged with its time in
 * microseconds since the host's frame interrupt, together with a snapshot of
 * the registers and the palette at the start of each host frame. The composer
 * redraws the last complete host frame with the registers as they were on
 * each of its lines (bus_raster_frame), whatever the phase between the host's
 * frame and the HDMI frame. */
#define RLOG_MAX 1024u                          /* power of two, about two frames */
#define RLOG_REGS 28u
static rlog_t rlog[RLOG_MAX];
static volatile uint32_t rlog_head;             /* entries ever logged */
static uint8_t  rsnap_regs[3][RLOG_REGS];
static uint16_t rsnap_pal[3][256];
static volatile uint32_t rframe_id;             /* host frames begun */
static uint32_t rframe_first[4];                /* rlog_head at the start of frame id & 3 */
static uint32_t rframe_start_us;
static bool rframe_contiguous;
static uint32_t rframe_period_us;               /* 0 until learned */
static uint32_t int_period_us;                  /* measured on /INT only */
static raster_sync_t status_sync;
static uint32_t status_frames;
static uint32_t blank_delay, blank_relocks;
static uint8_t  rprev_regs[RLOG_REGS];
static uint32_t rlog_dropped;

/* registers the renderer reads: 0-13, 18, 20, 21, 23, 25, 26, 27 */
static inline bool rlog_wanted(unsigned r) {
    return r <= 13u || r == 18u || r == 20u || r == 21u || r == 23u || (r >= 25u && r <= 27u);
}

static inline void __not_in_flash_func(rlog_push)(uint8_t kind, uint8_t idx, uint16_t val, uint32_t now) {
    uint32_t h = rlog_head;
    uint32_t dt = now - rframe_start_us;
    rlog_t *e = &rlog[h & (RLOG_MAX - 1u)];
    e->t = dt > 0xFFFFu ? 0xFFFFu : (uint16_t)dt;
    e->kind = kind;
    e->idx = idx;
    e->val = val;
    rlog_head = h + 1u;
}

/* Console "vsnap": the shadow's GRAPHIC 5 page 0 as it was when the host
 * switched the display off in that mode (the end of the boot logo): for each
 * line, the colour of the dots at x = 120 and x = 300 */
static char vsnap_buf[2][256];
static volatile bool vsnap_valid;

void bus_print_vsnap(void) {
    if (!vsnap_valid) { printf("vsnap: nothing captured yet\n"); return; }
    for (unsigned c = 0; c < 2; c++) {
        printf("x=%u: ", c ? 300u : 120u);
        for (unsigned y = 0; y < 256; y++) {
            putchar(vsnap_buf[c][y]);
            if ((y & 63u) == 63u) { putchar('\n'); printf("      "); sleep_us(3000); }
        }
        printf("\n");
    }
}

static void __not_in_flash_func(vsnap_take)(void) {
    for (unsigned y = 0; y < 256; y++)
        for (unsigned c = 0; c < 2; c++) {
            uint8_t b = msx2->vram[y * 128u + (c ? 75u : 30u)];
            vsnap_buf[c][y] = "0123"[b >> 6];
        }
    vsnap_valid = true;
}

static void rev_note(unsigned r, uint8_t v, uint32_t now);

/* Compare the shadow's registers with their last logged values after a write. */
static inline void __not_in_flash_func(rlog_after_write)(uint8_t pal_before, uint32_t palgen_before) {
    uint32_t now = timer_hw->timerawl;
    for (unsigned r = 0; r < RLOG_REGS; r++) {
        uint8_t v = msx2->regs[r];
        if (v != rprev_regs[r]) {
            if (r == 1 && (rprev_regs[1] & 0x40) && !(v & 0x40) && msx2->regs[0] == 0x08) vsnap_take();
            rprev_regs[r] = v;
            rev_note(r, v, now);
            if (rlog_wanted(r)) rlog_push(0, (uint8_t)r, v, now);
        }
    }
    if (msx2->pal_gen != palgen_before)
        rlog_push(1, pal_before, msx2->palette[pal_before], now);
}

/* Register event history (console "hist"): every change of the registers that
 * place or switch the picture (R#0, R#1, R#2, R#8, R#9, R#18, R#23, R#25) with
 * the host frame and the microseconds into it. */
#define HIST_MAX 192u
typedef struct { uint16_t frame; uint16_t dt; uint8_t reg; uint8_t val; } rev_t;
static rev_t rev[HIST_MAX];
static uint32_t rev_n;

static void __not_in_flash_func(rev_note)(unsigned r, uint8_t v, uint32_t now) {
    if (r == 0 || r == 1 || r == 2 || r == 8 || r == 9 || r == 18 || r == 23 || r == 25) {
        rev_t *e = &rev[rev_n % HIST_MAX];
        e->frame = (uint16_t)rframe_id;
        e->dt = (uint16_t)(now - rframe_start_us);
        e->reg = (uint8_t)r;
        e->val = v;
        rev_n++;
    }
}

void bus_print_hist(void) {
    printf("register events (host frame @us R#=value), last %u:\n", (unsigned)HIST_MAX);
    uint32_t n = rev_n, first = n > HIST_MAX ? n - HIST_MAX : 0;
    for (uint32_t i = first; i < n; i++) {
        const rev_t *e = &rev[i % HIST_MAX];
        printf("%u@%u R%u=%02X%c", e->frame, e->dt, e->reg, e->val, ((i - first) & 7u) == 7u ? '\n' : ' ');
        if (((i - first) & 7u) == 7u) sleep_us(3000);
    }
    printf("\n");
}

/* A host frame begins: snapshot the registers and the palette. */
static inline void __not_in_flash_func(rframe_begin)(uint32_t now) {
    /* The first snapshot after a gap or a clock change may follow an
     * incomplete frame. Never replay that interval as a complete one. */
    uint32_t dt = now - rframe_start_us;
    rframe_contiguous = dt >= rframe_period_us - 800u && dt <= rframe_period_us + 800u;
    uint32_t id = rframe_id + 1u;
    rframe_first[id & 3u] = rlog_head;
    uint8_t *sr = rsnap_regs[id % 3u];
    uint16_t *sp = rsnap_pal[id % 3u];
    for (unsigned r = 0; r < RLOG_REGS; r++) { sr[r] = msx2->regs[r]; rprev_regs[r] = sr[r]; }
    for (unsigned i = 0; i < 256u; i++) sp[i] = msx2->palette[i];
    rframe_start_us = now;
    rframe_id = id;
}

static inline void __not_in_flash_func(status_frame_sample)(void) {
    /* The handler can disable IE1 between the split and vertical blank.
     * A locked hardware clock always wins. */
    if (!host_seen_msx2 || !(msx2->regs[1] & 0x20)) {
        if (status_sync.saw_line_read) status_sync = (raster_sync_t){0};
        return;
    }
    uint32_t now = timer_hw->timerawl;
    uint32_t period = raster_status_read(&status_sync, msx2->regs[15], now,
                                         (msx2->regs[0] & 0x10) != 0);
    if (!period || (int_period_us && now - stats.int_last_us <= 3u * int_period_us)) return;
    rframe_period_us = period;
    status_frames++;
    rframe_begin(now);
}
/* The last complete host frame for the composer (core0): its registers at the
 * frame start, its log, and the frame period. False when the host gives no
 * frame interrupts (or there has been none for a while). */
bool __not_in_flash_func(bus_raster_frame)(rlog_t *out, unsigned max, unsigned *n,
                                           uint8_t regs[28], uint16_t pal[256], uint32_t *period_us) {
    uint32_t id = rframe_id;
    uint32_t period = rframe_period_us;
    if (id < 2u || !period || !rframe_contiguous ||
        timer_hw->timerawl - rframe_start_us > 3u * period) return false;
    uint32_t f = id - 1u;
    uint32_t first = rframe_first[f & 3u], end = rframe_first[id & 3u];
    uint32_t count = end - first;
    if (count > max || rlog_head - first > RLOG_MAX) { rlog_dropped++; count = 0; }
    for (uint32_t i = 0; i < count; i++) out[i] = rlog[(first + i) & (RLOG_MAX - 1u)];
    for (unsigned r = 0; r < RLOG_REGS; r++) regs[r] = rsnap_regs[f % 3u][r];
    for (unsigned i = 0; i < 256u; i++) pal[i] = rsnap_pal[f % 3u][i];
    *n = count;
    *period_us = period;
    return true;
}
/* Would applying this write change the MSX2 shadow's command registers
 * (R#32 and up)? Port 99h: the second byte of a register write; 9Bh: the
 * indirect register pointer. */
static inline bool __not_in_flash_func(m2_cmd_reg_write)(uint32_t nib, uint8_t data) {
    switch (nib - VDP_NIBBLE_FIRST) {
    case V9958_PORT_CTRL:     return msx2->second && (data & 0x80) && (data & 0x3F) >= 32;
    case V9958_PORT_INDIRECT: return msx2->reg_ptr >= 32;
    default:                  return false;
    }
}

/* Replay what went by on the VDP ports into the shadow chips. Both shadows
 * are fed all the time, so the one that is shown has been complete from the
 * start. While the MSX2 shadow is running a command (the real VDP finished it
 * sooner, as the CPU went on), a write to its command registers waits in the
 * ring until the command is done; everything before it has been applied. */
static inline void __not_in_flash_func(snoop_drain)(uint32_t *tail) {
    static uint32_t hold_t0;
    static bool holding;
    uint32_t head = snoop_head();
    uint32_t backlog = (head - *tail) & (SNOOP_RING_WORDS - 1u);
    if (backlog > stats.snoop_max_backlog) stats.snoop_max_backlog = backlog;
    while (*tail != head) {
        uint32_t ev = snoop_ring[*tail];
        uint32_t nib = EV_PORT(ev);
        bool is_read = EV_IS_READ(ev);
        uint8_t data = (uint8_t)EV_DATA(ev);
        if (!is_read && nib >= VDP_NIBBLE_FIRST && nib <= VDP_NIBBLE_LAST &&
            v9958_cmd_busy(msx2) && !msx2->cmd.transfer_ready &&
            m2_cmd_reg_write(nib, data)) {
            uint32_t now = timer_hw->timerawl;
            if (!holding) { holding = true; hold_t0 = now; stats.m2_holds++; }
            if (now - hold_t0 < M2_HOLD_MAX_US) return;
            stats.m2_hold_timeouts++;           /* the engine is stuck: go on */
        }
        holding = false;
        *tail = (*tail + 1u) & (SNOOP_RING_WORDS - 1u);
        stats.snoop_events++;
        stats.snoop_last[stats.snoop_last_pos & 7u] = ev;
        stats.snoop_last_pos++;
        if (nib < VDP_NIBBLE_FIRST || nib > VDP_NIBBLE_LAST) {
            stats.snoop_ignored++;
            continue;
        }
        unsigned port = nib - VDP_NIBBLE_FIRST;
        if (is_read) {
            stats.snoop_reads[nib]++;
            if (port == V9958_PORT_CTRL) status_frame_sample();
            if (!host_seen_msx2) t9918_snoop_read(t9918, port & 1u);
            (void)v9958_read_port(msx2, (uint8_t)port);
        } else {
            stats.snoop_writes[nib]++;
            if (port >= V9958_PORT_PALETTE) host_seen_msx2 = true;
            if (!host_seen_msx2) t9918_snoop_write(t9918, port & 1u, data);
            uint8_t pal_before = msx2->pal_index;
            uint32_t palgen_before = msx2->pal_gen;
            v9958_write_port(msx2, (uint8_t)port, data);
            rlog_after_write(pal_before, palgen_before);
        }
    }
}

/* Frame interrupt of the host VDP: /INT goes low when the frame ends and stays
 * low until its handler reads S#0. Only seen while we do not pull /INT
 * ourselves (our own V9990 interrupt is rare). */
static inline void __not_in_flash_func(host_int_sample)(uint32_t now) {
    static bool prev_low;
    if (sio_hw->gpio_oe & (1u << PIN_INT)) return;
    bool low = !gpio_get(PIN_INT);
    if (low && !prev_low) {
        stats.int_edges++;
        uint32_t dt = now - stats.int_last_us;
        /* a frame, not a line interrupt: about one period after the last
         * frame (any period between 33 and 100Hz until it is learned) */
        bool frame = int_period_us ? (dt + 800u >= int_period_us && dt <= int_period_us + 800u)
                                      : (dt >= 10000u && dt <= 30000u);
        uint32_t corrected = raster_blank_period(blank_delay, dt, msx2->regs[0],
                                                  msx2->regs[1], msx2->regs[9]);
        if (int_period_us && corrected) {
            /* Discard the partial frame and time the next complete one. */
            int_period_us = rframe_period_us = corrected;
            blank_delay = 0;
            blank_relocks++;
            stats.int_last_us = now;
            rframe_begin(now);
        } else if (frame) {
            blank_delay = host_seen_msx2 ? raster_blank_delay(msx2->regs[0], msx2->regs[1],
                msx2->regs[9], msx2->regs[19], msx2->regs[23]) : 0;
            stats.int_frames++;
            stats.int_period_sum += dt;
            if (!stats.int_period_min || dt < stats.int_period_min) stats.int_period_min = dt;
            if (dt > stats.int_period_max) stats.int_period_max = dt;
            int_period_us = int_period_us ? (int_period_us * 7u + dt) / 8u : dt;
            rframe_period_us = int_period_us;
            stats.int_last_us = now;
            rframe_begin(now);
        } else if (dt > 3u * (int_period_us ? int_period_us : 30000u)) {
            int_period_us = 0;                      /* lost: learn it again */
            stats.int_last_us = now;
        }
    }
    prev_low = low;
}

static volatile bool pause_req, paused;

bool bus_pause_core1(bool pause) {
    pause_req = pause;
    if (!pause) return true;
    for (uint32_t t0 = timer_hw->timerawl; !paused; )
        if (timer_hw->timerawl - t0 > 50000u) return false;
    return true;
}

static void __not_in_flash_func(loop_vdp)(void) {
    uint32_t tail = 0, snoop_tail = 0;
    bool in_reset = false;
    uint32_t t0 = timer_hw->timerawl;
    bool m2_was_busy = false;
    uint32_t m2_start = 0;

    for (;;) {
        if (pause_req) {
            paused = true;
            while (pause_req) tight_loop_contents();
            paused = false;
            t0 = timer_hw->timerawl;
        }
        uint32_t head = ring_head();
        stat_loop(head, tail, &t0);
        while (tail != head) {
            uint32_t ev = ring[tail];
            tail = (tail + 1u) & (RING_WORDS - 1u);
            stat_event(ev);
            uint8_t port = (uint8_t)EV_PORT(ev);
            bool is_read = EV_IS_READ(ev);
            uint32_t e0 = timer_hw->timerawl;
            if (is_read) ordered_read();
            if (port < 8) {
                if (is_read)
                    (void)v9990_read_port(v9990, port);
                else
                    v9990_write_port(v9990, port, (uint8_t)EV_DATA(ev));
                refresh_vdp();
                /* Interrupt handlers return a few microseconds after
                 * clearing P#6, so drop /INT right away or the Z80 would
                 * be interrupted a second time. */
                int_assert(v9990_irq_pending(v9990));
            }
            uint32_t edt = timer_hw->timerawl - e0;
            if (edt > stats.max_event_us) stats.max_event_us = edt;
            snoop_drain(&snoop_tail);       /* a long burst must not starve the shadow */
        }
        snoop_drain(&snoop_tail);

        /* short slices keep bus events from waiting long */
        if (v9990->cmd.op) {
            uint32_t c0 = timer_hw->timerawl;
            if (v9990_cmd_step(v9990, v9990_cmd_fast(v9990) ? V9990_CMD_FAST_SLICE : V9990_CMD_SLICE))
                refresh_vdp();
            uint32_t cdt = timer_hw->timerawl - c0;
            stats.cmd_us += cdt;
            if (cdt > stats.max_cmd_us) stats.max_cmd_us = cdt;
            stats.cmd_slices++;
        }

        /* MSX2 shadow command engine: flat out, giving way to V9990 bus events
         * (v9958_cmd_watch). It only has to end up with the same VRAM. */
        bool m2_busy = v9958_cmd_busy(msx2);
        uint32_t now = timer_hw->timerawl;
        if (m2_busy && !m2_was_busy) { m2_start = now; stats.m2_cmd_started++; }
        if (m2_busy) {
            (void)v9958_cmd_step(msx2, M2_CMD_SLICE);
            uint32_t d = timer_hw->timerawl - now;
            stats.m2_cmd_us += d;
            stats.m2_cmd_slices++;
            if (d > stats.m2_max_slice_us) stats.m2_max_slice_us = d;
            m2_busy = v9958_cmd_busy(msx2);
        }
        if (!m2_busy && m2_was_busy) {
            uint32_t dur = timer_hw->timerawl - m2_start;
            stats.m2_cmd_total_us += dur;
            if (dur > stats.m2_cmd_max_us) stats.m2_cmd_max_us = dur;
        }
        m2_was_busy = m2_busy;
        host_int_sample(now);

        v9990_hr_tick(v9990, timer_hw->timerawl);
        v9990_ce_tick(v9990, timer_hw->timerawl);
        read_table[V9990_PORT_STATUS] = v9990_peek_port(v9990, V9990_PORT_STATUS);
        read_table[V9990_PORT_INT_FLAG] = v9990_peek_port(v9990, V9990_PORT_INT_FLAG);

        int_assert(v9990_irq_pending(v9990));

        bool reset = !gpio_get(PIN_RESET);
        if (reset && !in_reset) {
            stats.resets++;
            v9990_reset(v9990);
            refresh_vdp();
            t9918_reset(t9918);
            v9958_reset(msx2);
            host_seen_msx2 = false;
            rframe_id = 0;
            rframe_period_us = 0;
            int_period_us = stats.int_last_us = 0;
            status_sync = (raster_sync_t){0};
            blank_delay = blank_relocks = status_frames = 0;
            rlog_head = 0;
            for (unsigned r = 0; r < RLOG_REGS; r++) rprev_regs[r] = msx2->regs[r];
        }
        in_reset = reset;
    }
}

void __not_in_flash_func(bus_core1_main)(void) {
    loop_vdp();
}

/* Hard fault: remember where it happened and park this core. The other core
 * keeps USB alive so that "stat" can report it. Every open collector line is
 * let go first so that the MSX is not held up. */
void __attribute__((used)) bus_fault_record(uint32_t *frame) {
    stats.fault_pc = frame[6];
    stats.fault_lr = frame[5];
    stats.fault_core = get_core_num() + 1u;
    int_assert(false);
    gpio_init(PIN_WAIT);                    /* from the read SM back to SIO, as inputs */
    gpio_init(PIN_BUSDIR);
    for (;;) __asm volatile("wfi");
}

void __attribute__((naked)) isr_hardfault(void) {
    __asm volatile(
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "b bus_fault_record\n");
}

void __attribute__((optimize("Os"))) bus_print_stats(bool reset) {
    static uint32_t prev_loops, prev_us;
    uint32_t now = timer_hw->timerawl;
    uint32_t loops = stats.loops;
    printf("core1: %lu loops (%lu/ms since last stat), max pass %lu us, "
           "max backlog %lu/%u, MSX resets %lu, ordered-read timeouts %lu\n",
           (unsigned long)loops,
           (unsigned long)((loops - prev_loops) / ((now - prev_us) / 1000u + 1u)),
           (unsigned long)stats.max_loop_us, (unsigned long)stats.max_backlog,
           (unsigned)RING_WORDS, (unsigned long)stats.resets,
           (unsigned long)stats.read_timeouts);
    prev_loops = loops;
    prev_us = now;
    if (stats.fault_core)
        printf("HARD FAULT on core%lu: pc %08lx lr %08lx\n",
               (unsigned long)stats.fault_core - 1u,
               (unsigned long)stats.fault_pc, (unsigned long)stats.fault_lr);
    printf("V9990 events %lu; port w/r:", (unsigned long)stats.events);
    for (uint p = 0; p < 16; p++)
        if (stats.writes[p] || stats.reads[p])
            printf(" %X:%lu/%lu", p, (unsigned long)stats.writes[p],
                   (unsigned long)stats.reads[p]);
    printf("\nlast events (old->new):");
    uint32_t pos = stats.last_pos;
    for (uint i = 0; i < 8; i++) {
        uint32_t ev = stats.last_ev[(pos + i) & 7u];
        printf(" %c%X=%02X", EV_IS_READ(ev) ? 'R' : 'W', (unsigned)EV_PORT(ev),
               (unsigned)EV_DATA(ev));
    }
    printf("\n/INT %s, /WAIT %s, /BUSDIR %s, /RESET %s\n",
           (sio_hw->gpio_oe & (1u << PIN_INT)) ? "ASSERTED" : "released",
           gpio_get(PIN_WAIT) ? "high" : "LOW",
           gpio_get(PIN_BUSDIR) ? "high" : "LOW",
           gpio_get(PIN_RESET) ? "high" : "LOW");
    if (v9990) {
        const v9990_t *v = v9990;
        printf("V9990: status %02X int_flags %02X int_enable(R9) %02X irq %d, "
               "cmd op %X remaining %u x %u, P#7 %02X\n",
               v->status, v->int_flags, v->regs[V9990_R_INT_ENABLE],
               v9990_irq_pending(v), v->cmd.op, v->cmd.remaining_x, v->cmd.remaining_y,
               v->sys_ctrl);
        printf("regs:");
        for (uint r = 0; r < 64; r++) printf("%s%02X", (r & 15) ? " " : "\n ", v->regs[r]);
        printf("\nread_table:");
        for (uint p = 0; p < 8; p++) printf(" %02lX", (unsigned long)read_table[p] & 0xFF);
        printf("\nR#17 writes by display line:");
        for (uint l = 0; l < 256; l++)
            if (v->restart_hist[l]) printf(" %u:%lu", l, (unsigned long)v->restart_hist[l]);
        if (reset) memset((void *)v->restart_hist, 0, sizeof v->restart_hist);
        printf("\n");
    }
    printf("9918 snoop: %lu events (%lu outside 98h-9Bh), max backlog %lu/%u; port w/r:",
           (unsigned long)stats.snoop_events, (unsigned long)stats.snoop_ignored,
           (unsigned long)stats.snoop_max_backlog, (unsigned)SNOOP_RING_WORDS);
    for (uint p = 0; p < 16; p++)
        if (stats.snoop_writes[p] || stats.snoop_reads[p])
            printf(" %02X:%lu/%lu", 0x90u + p, (unsigned long)stats.snoop_writes[p],
                   (unsigned long)stats.snoop_reads[p]);
    printf("\nlast snooped (old->new):");
    pos = stats.snoop_last_pos;
    for (uint i = 0; i < 8; i++) {
        uint32_t ev = stats.snoop_last[(pos + i) & 7u];
        printf(" %c%02X=%02X", EV_IS_READ(ev) ? 'R' : 'W', (unsigned)(0x90u + EV_PORT(ev)),
               (unsigned)EV_DATA(ev));
    }
    printf("\n");
    printf("host VDP: %s (host=%s), MSX2 shadow %s mode %u, R#0-R#9:", bus_host_is_msx2() ? "MSX2" : "9918",
           host_mode == 0 ? "auto" : host_mode == 1 ? "9918" : "msx2",
           v9958_cmd_busy(msx2) ? "BUSY" : "idle", (unsigned)v9958_mode(msx2));
    for (uint r = 0; r < 10; r++) printf(" %02X", msx2->regs[r]);
    printf("\nMSX2 shadow engine: %lu commands, busy %lu us (%lu slices), longest slice %lu us, "
           "longest command %lu us, total %lu us; events held %lu (timeouts %lu)\n",
           (unsigned long)stats.m2_cmd_started, (unsigned long)stats.m2_cmd_us,
           (unsigned long)stats.m2_cmd_slices, (unsigned long)stats.m2_max_slice_us,
           (unsigned long)stats.m2_cmd_max_us, (unsigned long)stats.m2_cmd_total_us,
           (unsigned long)stats.m2_holds, (unsigned long)stats.m2_hold_timeouts);
    printf("host /INT: %lu falling edges, %lu frame periods", (unsigned long)stats.int_edges,
           (unsigned long)stats.int_frames);
    if (stats.int_frames)
        printf(", avg %lu us (%lu.%02lu Hz), min %lu max %lu us",
               (unsigned long)(stats.int_period_sum / stats.int_frames),
               (unsigned long)(100000000ull * stats.int_frames / stats.int_period_sum / 100u),
               (unsigned long)(100000000ull * stats.int_frames / stats.int_period_sum % 100u),
               (unsigned long)stats.int_period_min, (unsigned long)stats.int_period_max);
    printf("\n");
    printf("raster vertical blank relocks %lu\n", (unsigned long)blank_relocks);
    printf("raster status-read frames %lu\n", (unsigned long)status_frames);
    printf("raster log: host frame %lu, period %lu us, %lu entries logged, %lu frames too big for the composer\n",
           (unsigned long)rframe_id, (unsigned long)rframe_period_us, (unsigned long)rlog_head,
           (unsigned long)rlog_dropped);
    static uint32_t prev_frame, prev_frame_us;
    uint32_t fr = dvi_lines.frame;
    printf("frames %lu in %lu ms; command engine busy %lu us (%lu slices), longest slice %lu us, "
           "longest bus event %lu us\n",
           (unsigned long)(fr - prev_frame), (unsigned long)((now - prev_frame_us) / 1000u),
           (unsigned long)stats.cmd_us, (unsigned long)stats.cmd_slices,
           (unsigned long)stats.max_cmd_us, (unsigned long)stats.max_event_us);
    printf("dvi: late IRQs %lu, output restarts %lu\n",
           (unsigned long)dvi_lines.dma_late, (unsigned long)dvi_lines.dma_restarts);
    dvi_print_debug();
    prev_frame = fr;
    prev_frame_us = now;
    uint32_t n = dvi_lines.render_lines;
    printf("render: %lu output lines, avg %lu us, max %lu us, late %lu; V9990 picture %lu lines x%lu "
           "(budget %lu us per output line)\n",
           (unsigned long)n, (unsigned long)(n ? dvi_lines.render_us / n : 0),
           (unsigned long)dvi_lines.render_max_us, (unsigned long)dvi_lines.render_late,
           (unsigned long)dvi_lines.src_height, (unsigned long)dvi_lines.scale,
           (unsigned long)(3178u / 100u));
    if (reset) {
        stats.cmd_us = 0;
        stats.cmd_slices = 0;
        stats.max_cmd_us = 0;
        stats.max_event_us = 0;
        stats.read_timeouts = 0;
        dvi_lines.render_lines = 0;
        dvi_lines.render_us = 0;
        dvi_lines.render_max_us = 0;
        dvi_lines.render_late = 0;
        stats.max_loop_us = 0;
        stats.max_backlog = 0;
        stats.snoop_max_backlog = 0;
        stats.m2_cmd_us = 0;
        stats.m2_cmd_slices = 0;
        stats.m2_max_slice_us = 0;
        stats.m2_holds = 0;
        stats.m2_hold_timeouts = 0;
        stats.m2_cmd_started = 0;
        stats.m2_cmd_total_us = 0;
        stats.m2_cmd_max_us = 0;
        stats.int_frames = 0;
        stats.int_period_sum = 0;
        stats.int_period_min = 0;
        stats.int_period_max = 0;
    }
}

/* Console "vram": CRC32 of each 64KB VRAM block, for comparing with a replay
 * of the same program on a PC (an all-zero block gives d7978eeb). The shadow
 * VDPs' memory follows. */
static uint32_t crc32_block(const volatile uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u));
    }
    return ~c;
}

void bus_print_vram_crc(void) {
    printf("V9990 vram crc:");
    for (uint i = 0; i < 8; i++)
        printf(" %08lx", (unsigned long)crc32_block(
                   (i < 4 ? v9990->vram : v9990->vram1) + (i & 3u) * 65536u, 65536u));
    printf("\n9918 vram crc (16KB): %08lx\nMSX2 vram crc (64KB blocks):",
           (unsigned long)crc32_block(t9918->vram, T9918_VRAM_SIZE));
    for (uint i = 0; i < 4; i++)
        printf(" %08lx", (unsigned long)crc32_block(msx2->vram + i * 65536u, 65536u));
    printf("\n");
}

void bus_debug_out(unsigned port, unsigned value) {
    v9990_write_port(v9990, (uint8_t)(port & 15u), (uint8_t)value);
    printf("P#%X <- %02X\n", port & 15u, value & 0xFFu);
}
