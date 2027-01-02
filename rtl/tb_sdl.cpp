// tb_sdl.cpp - interactive SDL2 window, PS/2 keyboard, 5-wire quadrature
// mouse, floppy throttle and stdio UART harness for soc.v and soc_ula.v.
//
//   tb_sdl [--rom] [--scale N] [--mhz MHZ] [--disk KBPS] [--raw-crt]
//          [--phosphor digital|p39|p4|p3] [--bench-ms MS] [--selftest]
//          IMAGE.hex DISKS
//
// Interactive runs dedicate a high-priority worker thread to Verilator
// machine stepping while the main thread handles SDL2 events, stdio UART
// I/O, 59.94 Hz monochrome CRT phosphor excitation and Metal presentation
// across lock-free single-producer/single-consumer rings and packed 1-bit
// triple buffers.

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#ifdef TOP_ULA
#include "Vsoc_ula.h"
#include "Vsoc_ula___024root.h"
typedef Vsoc_ula TopSoc;
#define SOC_SYM(field) soc_ula__DOT__##field
#else
#include "Vsoc.h"
#include "Vsoc___024root.h"
typedef Vsoc TopSoc;
#define SOC_SYM(field) soc__DOT__##field
#endif
#ifndef CLK_DIV
#define CLK_DIV 1
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <string>
#include <termios.h>
#include <thread>
#include <unistd.h>
#include <vector>
#ifdef __APPLE__
#include <pthread.h>
#include <pthread/qos.h>
#endif

#ifndef W
#define W 16
#endif
#ifndef AB
#define AB 16
#endif
#ifndef MSEC
#define MSEC 1200
#endif
#ifndef DISP_W
#define DISP_W (W == 16 ? 512 : 768)
#endif
#ifndef DISP_H
#define DISP_H (W == 16 ? 342 : 576)
#endif
#ifndef DISP_BASE
#define DISP_BASE (W == 64 ? 0x4000 : 0x8000)
#endif

static_assert((DISP_W % 64) == 0, "DISP_W must be a multiple of 64");
static const int LOGW = (W == 64 ? 6 : W == 32 ? 5 : 4);
static const size_t CELLS = (size_t)1 << AB;
static const size_t MEM_BYTES = CELLS * (W / 8);
static const size_t DISP_CELLS = (size_t)DISP_W * DISP_H / W;
static const int ROW_U64 = DISP_W / 64;
static const size_t PLANE_U64 = (size_t)DISP_H * ROW_U64;
static const int CRT_W = DISP_W * 2;
static const int CRT_H = DISP_H * 2;
static const size_t KROM_LIMIT = 4096;
static const size_t DISK_BLOCK = 1024;

// Lock-free single-producer/single-consumer ring buffer with cache-line
// separated indices so UI and Verilator threads never contend on a line.
template <typename T, size_t CAP>
struct SpscRing {
    static_assert((CAP & (CAP - 1)) == 0, "CAP must be a power of two");
    alignas(64) std::atomic<size_t> head{0};
    alignas(64) std::atomic<size_t> tail{0};
    T buf[CAP] = {};

    size_t free_slots() const {
        size_t h = head.load(std::memory_order_relaxed);
        size_t t = tail.load(std::memory_order_acquire);
        return (h - t >= CAP) ? 0 : (CAP - (h - t));
    }

    bool empty() const {
        return head.load(std::memory_order_acquire) ==
               tail.load(std::memory_order_relaxed);
    }

    bool push(const T &v) {
        size_t h = head.load(std::memory_order_relaxed);
        size_t t = tail.load(std::memory_order_acquire);
        if (h - t >= CAP) return false;
        buf[h & (CAP - 1)] = v;
        head.store(h + 1, std::memory_order_release);
        return true;
    }

    bool peek(T &out) const {
        size_t t = tail.load(std::memory_order_relaxed);
        size_t h = head.load(std::memory_order_acquire);
        if (t == h) return false;
        out = buf[t & (CAP - 1)];
        return true;
    }

    void drop() {
        size_t t = tail.load(std::memory_order_relaxed);
        tail.store(t + 1, std::memory_order_release);
    }

    bool pop(T &out) {
        size_t t = tail.load(std::memory_order_relaxed);
        size_t h = head.load(std::memory_order_acquire);
        if (t == h) return false;
        out = buf[t & (CAP - 1)];
        tail.store(t + 1, std::memory_order_release);
        return true;
    }
};

// Lock-free 3-slot packed 1-bit framebuffer exchange (bit = 1 for ink, 0 for
// lit background).  The producer owns write_idx, the consumer owns read_idx,
// and shared holds the middle mailbox slot index plus bit 2 (new frame).
struct TriplePlane {
    std::vector<uint64_t> slots[3];
    int write_idx = 0;
    int read_idx = 1;
    alignas(64) std::atomic<int> shared{2};

    TriplePlane() {
        for (int i = 0; i < 3; i++) slots[i].assign(PLANE_U64, 0ull);
    }

    uint64_t *back() { return slots[write_idx].data(); }

    void publish() {
        int prev = shared.exchange(write_idx | 4, std::memory_order_acq_rel);
        write_idx = prev & 3;
    }

    bool acquire() {
        int cur = shared.load(std::memory_order_relaxed);
        if (!(cur & 4)) return false;
        int prev = shared.exchange(read_idx, std::memory_order_acq_rel);
        read_idx = prev & 3;
        return true;
    }

    const uint64_t *front() const { return slots[read_idx].data(); }
};

enum PhosphorMode {
    PHOS_DIGITAL = 0,
    PHOS_P39     = 1,
    PHOS_P4      = 2,
    PHOS_P3      = 3
};

static const char *phosphor_name(PhosphorMode pm) {
    switch (pm) {
        case PHOS_P39: return "P39 green CRT";
        case PHOS_P4:  return "P4 white CRT";
        case PHOS_P3:  return "P3 amber CRT";
        default:       return "digital";
    }
}

struct CrtLut {
    uint32_t lut[4][256];
    float vig_x[CRT_W];
    float vig_y[CRT_H];

    CrtLut() {
        for (int x = 0; x < CRT_W; x++) {
            float u = (2.0f * (float)x / (float)(CRT_W - 1)) - 1.0f;
            vig_x[x] = 1.0f - 0.055f * u * u;
        }
        for (int y = 0; y < CRT_H; y++) {
            float v = (2.0f * (float)y / (float)(CRT_H - 1)) - 1.0f;
            vig_y[y] = 1.0f - 0.055f * v * v;
        }
        for (int i = 0; i < 256; i++) {
            float t = (float)i / 255.0f;
            // P39 long-persistence green phosphor applies a saturation knee.
            float g39 = t * (2.0f - t);
            uint32_t r1 = (uint32_t)std::min(255.0f, 6.0f  + 52.0f  * std::pow(g39, 1.5f));
            uint32_t g1 = (uint32_t)std::min(255.0f, 16.0f + 236.0f * g39);
            uint32_t b1 = (uint32_t)std::min(255.0f, 9.0f  + 96.0f  * std::pow(g39, 1.3f));
            lut[PHOS_P39][i] = 0xFF000000u | (r1 << 16) | (g1 << 8) | b1;

            // P4 paper-white phosphor emits warm white light over dark glass.
            float gp4 = std::pow(t, 0.88f);
            uint32_t r2 = (uint32_t)std::min(255.0f, 16.0f + 226.0f * gp4);
            uint32_t g2 = (uint32_t)std::min(255.0f, 18.0f + 229.0f * gp4);
            uint32_t b2 = (uint32_t)std::min(255.0f, 22.0f + 231.0f * gp4);
            lut[PHOS_P4][i] = 0xFF000000u | (r2 << 16) | (g2 << 8) | b2;

            // P3 amber phosphor maps excitation energy to warm amber light.
            float gp3 = t * (1.85f - 0.85f * t);
            uint32_t r3 = (uint32_t)std::min(255.0f, 18.0f + 237.0f * gp3);
            uint32_t g3 = (uint32_t)std::min(255.0f, 10.0f + 170.0f * std::pow(gp3, 1.12f));
            uint32_t b3 = (uint32_t)std::min(255.0f, 3.0f  + 28.0f  * std::pow(gp3, 1.8f));
            lut[PHOS_P3][i] = 0xFF000000u | (r3 << 16) | (g3 << 8) | b3;

            uint32_t d = (i >= 128) ? 255u : 0u;
            lut[PHOS_DIGITAL][i] = 0xFF000000u | (d << 16) | (d << 8) | d;
        }
    }
};
static const CrtLut g_crt_lut;

// CrtDisplay belongs exclusively to the main UI thread so phosphor math,
// vignette lookup and texture generation never stall Verilator stepping.
struct CrtDisplay {
    PhosphorMode phosphor = PHOS_DIGITAL;
    bool raw_crt = false;
    bool phos_primed = false;
    bool digital_dirty = true;
    int display_field = 0;
    std::vector<float> phos_energy;
    std::vector<float> beam_buf;
    std::vector<uint32_t> render_fb;

    CrtDisplay()
        : phos_energy((size_t)DISP_H * CRT_W, 0.0f),
          beam_buf((size_t)DISP_H * CRT_W, 0.0f),
          render_fb((size_t)CRT_W * CRT_H, 0xFFFFFFFFu) {}

    void pull_planes(TriplePlane &crt_tp, TriplePlane &coh_tp) {
        bool got_crt = crt_tp.acquire();
        bool got_coh = coh_tp.acquire();
        if ((raw_crt && got_crt) || (!raw_crt && got_coh))
            digital_dirty = true;
    }

    const uint64_t *active_plane(const TriplePlane &crt_tp, const TriplePlane &coh_tp) const {
        return raw_crt ? crt_tp.front() : coh_tp.front();
    }

    // excite_phosphor steps one 59.94 Hz wall-clock CRT field across the 2x
    // oversampled phosphor array with a 1-pole RS-170 video amplifier filter
    // (alpha=0.68), time-integrated per-field persistence (P39: 0.955, P3:
    // 0.86, P4: 0.76) and vertical Gaussian electron-beam spot wings (0.18) on
    // adjacent 525i interlace scanlines.
    void excite_phosphor(const uint64_t *src_plane, bool interlaced, int field_parity) {
        const float decay = (phosphor == PHOS_P39) ? 0.955f :
                            (phosphor == PHOS_P3)  ? 0.86f  : 0.76f;
        const float alpha = 0.68f;
        const bool do_interlace = interlaced && phos_primed;
        for (int y = 0; y < DISP_H; y++) {
            if (do_interlace && ((y & 1) != field_parity)) continue;
            float *erow = &phos_energy[(size_t)y * CRT_W];
            float *brow = &beam_buf[(size_t)y * CRT_W];
            const uint64_t *srow = &src_plane[(size_t)y * ROW_U64];
            float rc = (srow[0] & 1ull) ? 0.0f : 1.0f;
            for (int u = 0; u < ROW_U64; u++) {
                uint64_t w = srow[u];
                int base_x = u * 64;
                for (int b = 0; b < 64; b++, w >>= 1) {
                    int x = base_x + b;
                    float beam = (w & 1ull) ? 0.0f : 1.0f;
                    rc += alpha * (beam - rc);
                    brow[2 * x] = rc;
                    float d0 = erow[2 * x] * decay;
                    erow[2 * x] = (rc > d0) ? rc : d0;
                    rc += alpha * (beam - rc);
                    brow[2 * x + 1] = rc;
                    float d1 = erow[2 * x + 1] * decay;
                    erow[2 * x + 1] = (rc > d1) ? rc : d1;
                }
            }
        }
        if (do_interlace) {
            for (int y = (field_parity ^ 1); y < DISP_H; y += 2) {
                float *erow = &phos_energy[(size_t)y * CRT_W];
                const float *ba = (y > 0)          ? &beam_buf[(size_t)(y - 1) * CRT_W] : nullptr;
                const float *bb = (y + 1 < DISP_H) ? &beam_buf[(size_t)(y + 1) * CRT_W] : nullptr;
                if (ba && bb) {
                    for (int x2 = 0; x2 < CRT_W; x2++) {
                        float d = erow[x2] * decay;
                        float wing = 0.18f * (ba[x2] + bb[x2]);
                        erow[x2] = (wing > d) ? wing : d;
                    }
                } else {
                    const float *bn = ba ? ba : bb;
                    for (int x2 = 0; x2 < CRT_W; x2++) {
                        float d = erow[x2] * decay;
                        float wing = 0.18f * bn[x2];
                        erow[x2] = (wing > d) ? wing : d;
                    }
                }
            }
        }
        phos_primed = true;
    }

    const uint32_t *build_present_texture(const uint64_t *src_plane) {
        if (phosphor == PHOS_DIGITAL) {
            for (int y = 0; y < DISP_H; y++) {
                const uint64_t *srow = &src_plane[(size_t)y * ROW_U64];
                uint32_t *d0 = &render_fb[(size_t)(2 * y) * CRT_W];
                uint32_t *d1 = &render_fb[(size_t)(2 * y + 1) * CRT_W];
                for (int u = 0; u < ROW_U64; u++) {
                    uint64_t w = srow[u];
                    int base_x = u * 64;
                    for (int b = 0; b < 64; b++, w >>= 1) {
                        int x = base_x + b;
                        uint32_t px = (w & 1ull) ? 0xFF000000u : 0xFFFFFFFFu;
                        d0[2 * x] = px;  d0[2 * x + 1] = px;
                        d1[2 * x] = px;  d1[2 * x + 1] = px;
                    }
                }
            }
            return render_fb.data();
        }

        if (!phos_primed) excite_phosphor(src_plane, false, 0);

        const uint32_t *pal = g_crt_lut.lut[(int)phosphor];
        for (int y = 0; y < DISP_H; y++) {
            const float *e0 = &phos_energy[(size_t)y * CRT_W];
            const float *e1 = &phos_energy[(size_t)((y + 1 < DISP_H) ? (y + 1) : y) * CRT_W];
            uint32_t *d0 = &render_fb[(size_t)(2 * y) * CRT_W];
            uint32_t *d1 = &render_fb[(size_t)(2 * y + 1) * CRT_W];
            float vy0 = g_crt_lut.vig_y[2 * y];
            float vy1 = g_crt_lut.vig_y[2 * y + 1];
            for (int x2 = 0; x2 < CRT_W; x2++) {
                float vx = g_crt_lut.vig_x[x2];
                float c0 = e0[x2] * vy0 * vx;
                float gap = 0.86f * (0.50f * e0[x2] + 0.50f * e1[x2]) * vy1 * vx;
                int idx0 = (int)(c0 * 255.0f + 0.5f);
                int idx1 = (int)(gap * 255.0f + 0.5f);
                if (idx0 < 0) idx0 = 0; else if (idx0 > 255) idx0 = 255;
                if (idx1 < 0) idx1 = 0; else if (idx1 > 255) idx1 = 255;
                d0[x2] = pal[idx0];
                d1[x2] = pal[idx1];
            }
        }
        return render_fb.data();
    }
};

static std::atomic<bool> g_quit{false};
static struct termios g_orig_tio;
static bool g_have_tio = false;

static void restore_tty(void) {
    if (g_have_tio) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_orig_tio);
        g_have_tio = false;
    }
}

static void on_signal(int) {
    g_quit.store(true, std::memory_order_relaxed);
}

static void setup_tty(void) {
    if (!isatty(STDIN_FILENO)) return;
    if (tcgetattr(STDIN_FILENO, &g_orig_tio) != 0) return;
    struct termios raw = g_orig_tio;
    raw.c_lflag &= (tcflag_t)~(ICANON | ECHO);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0) {
        g_have_tio = true;
        atexit(restore_tty);
    }
}

// sdl_to_ps2 maps SDL scancodes to PS/2 Set-2 bytes matching rtl/hf_ring_kbd.v
// and forth/keymap.fs.  ext is true for 0xe0-prefixed keys.
static uint8_t sdl_to_ps2(SDL_Scancode sc, bool &ext) {
    ext = false;
    switch (sc) {
        case SDL_SCANCODE_ESCAPE:       return 0x76;
        case SDL_SCANCODE_1:            return 0x16;
        case SDL_SCANCODE_2:            return 0x1e;
        case SDL_SCANCODE_3:            return 0x26;
        case SDL_SCANCODE_4:            return 0x25;
        case SDL_SCANCODE_5:            return 0x2e;
        case SDL_SCANCODE_6:            return 0x36;
        case SDL_SCANCODE_7:            return 0x3d;
        case SDL_SCANCODE_8:            return 0x3e;
        case SDL_SCANCODE_9:            return 0x46;
        case SDL_SCANCODE_0:            return 0x45;
        case SDL_SCANCODE_MINUS:        return 0x4e;
        case SDL_SCANCODE_EQUALS:       return 0x55;
        case SDL_SCANCODE_BACKSPACE:    return 0x66;
        case SDL_SCANCODE_TAB:          return 0x0d;
        case SDL_SCANCODE_Q:            return 0x15;
        case SDL_SCANCODE_W:            return 0x1d;
        case SDL_SCANCODE_E:            return 0x24;
        case SDL_SCANCODE_R:            return 0x2d;
        case SDL_SCANCODE_T:            return 0x2c;
        case SDL_SCANCODE_Y:            return 0x35;
        case SDL_SCANCODE_U:            return 0x3c;
        case SDL_SCANCODE_I:            return 0x43;
        case SDL_SCANCODE_O:            return 0x44;
        case SDL_SCANCODE_P:            return 0x4d;
        case SDL_SCANCODE_LEFTBRACKET:  return 0x54;
        case SDL_SCANCODE_RIGHTBRACKET: return 0x5b;
        case SDL_SCANCODE_RETURN:       return 0x5a;
        case SDL_SCANCODE_LCTRL:        return 0x14;
        case SDL_SCANCODE_A:            return 0x1c;
        case SDL_SCANCODE_S:            return 0x1b;
        case SDL_SCANCODE_D:            return 0x23;
        case SDL_SCANCODE_F:            return 0x2b;
        case SDL_SCANCODE_G:            return 0x34;
        case SDL_SCANCODE_H:            return 0x33;
        case SDL_SCANCODE_J:            return 0x3b;
        case SDL_SCANCODE_K:            return 0x42;
        case SDL_SCANCODE_L:            return 0x4b;
        case SDL_SCANCODE_SEMICOLON:    return 0x4c;
        case SDL_SCANCODE_APOSTROPHE:   return 0x52;
        case SDL_SCANCODE_GRAVE:        return 0x0e;
        case SDL_SCANCODE_LSHIFT:       return 0x12;
        case SDL_SCANCODE_BACKSLASH:    return 0x5d;
        case SDL_SCANCODE_Z:            return 0x1a;
        case SDL_SCANCODE_X:            return 0x22;
        case SDL_SCANCODE_C:            return 0x21;
        case SDL_SCANCODE_V:            return 0x2a;
        case SDL_SCANCODE_B:            return 0x32;
        case SDL_SCANCODE_N:            return 0x31;
        case SDL_SCANCODE_M:            return 0x3a;
        case SDL_SCANCODE_COMMA:        return 0x41;
        case SDL_SCANCODE_PERIOD:       return 0x49;
        case SDL_SCANCODE_SLASH:        return 0x4a;
        case SDL_SCANCODE_RSHIFT:       return 0x59;
        case SDL_SCANCODE_KP_MULTIPLY:  return 0x7c;
        case SDL_SCANCODE_SPACE:        return 0x29;
        case SDL_SCANCODE_KP_7:         return 0x6c;
        case SDL_SCANCODE_KP_8:         return 0x75;
        case SDL_SCANCODE_KP_9:         return 0x7d;
        case SDL_SCANCODE_KP_MINUS:     return 0x7b;
        case SDL_SCANCODE_KP_4:         return 0x6b;
        case SDL_SCANCODE_KP_5:         return 0x73;
        case SDL_SCANCODE_KP_6:         return 0x74;
        case SDL_SCANCODE_KP_PLUS:      return 0x79;
        case SDL_SCANCODE_KP_1:         return 0x69;
        case SDL_SCANCODE_KP_2:         return 0x72;
        case SDL_SCANCODE_KP_3:         return 0x7a;
        case SDL_SCANCODE_KP_0:         return 0x70;
        case SDL_SCANCODE_KP_PERIOD:    return 0x71;

        case SDL_SCANCODE_KP_ENTER:     ext = true; return 0x5a;
        case SDL_SCANCODE_RCTRL:        ext = true; return 0x14;
        case SDL_SCANCODE_KP_DIVIDE:    ext = true; return 0x4a;
        case SDL_SCANCODE_HOME:         ext = true; return 0x6c;
        case SDL_SCANCODE_UP:           ext = true; return 0x75;
        case SDL_SCANCODE_PAGEUP:       ext = true; return 0x7d;
        case SDL_SCANCODE_LEFT:         ext = true; return 0x6b;
        case SDL_SCANCODE_RIGHT:        ext = true; return 0x74;
        case SDL_SCANCODE_END:          ext = true; return 0x69;
        case SDL_SCANCODE_DOWN:         ext = true; return 0x72;
        case SDL_SCANCODE_PAGEDOWN:     ext = true; return 0x7a;
        case SDL_SCANCODE_DELETE:       ext = true; return 0x71;
        default:                        return 0;
    }
}

struct MouseBtn {
    int tx, ty;
    bool down;
};

struct SdlMachine {
    TopSoc top;
    uint64_t cycles = 0;

    // Lock-free I/O and packed bitplane channels shared between UI and
    // Verilator threads.
    SpscRing<uint8_t, 512>   ps2_ring;
    SpscRing<MouseBtn, 128>  btn_ring;
    SpscRing<uint8_t, 4096>  uart_rx_ring;
    SpscRing<uint8_t, 16384> uart_tx_ring;
    alignas(64) std::atomic<int>      live_tx{0};
    std::atomic<int>                  live_ty{0};
    alignas(64) std::atomic<uint64_t> pub_cycles{0};
    std::atomic<bool>                 pub_interlaced{false};
    std::atomic<bool>                 pub_halted{false};
    TriplePlane crt_triple;
    TriplePlane coh_triple;

    // Main-thread console transcript assembled by drain_uart_tx().
    std::string console_log;

    // Disk images attached to station 2; only drive 0 writes back to disk.
    std::vector<std::vector<uint8_t>> disks;
    std::vector<std::string> disk_paths;
    bool disk0_dirty = false;
    uint32_t cached_disk_key = 0xFFFFFFFFu;
    uint16_t cached_disk_blocks = 0;
    uint16_t cached_disk_rdata = 0;

    uint64_t sim_hz = (uint64_t)MSEC * 1000ull * (uint64_t)CLK_DIV;
    uint64_t disk_word_rate = 0;
    uint64_t disk_acc = 0;
    bool disk_word_ready = false;
    uint16_t prev_disk_word = 0;
    bool prev_disk_rd = false;

    // Non-blocking PS/2 Set-2 waveform generator.
    bool ps2_active = false;
    int ps2_bits[11] = {};
    int ps2_bit_idx = 0;
    int ps2_phase = 0;
    int ps2_timer = 0;

    // Non-blocking 5-wire quadrature mouse stepper.
    int qx_phase = 0, qy_phase = 0;
    int hw_x = 0, hw_y = 0;
    int mouse_div = 0;
    int mouse_quiet = 32 * CLK_DIV;
    int step_burst = 0;
    int btn_hold = 0;

    // Worker-private packed 1-bit scanout buffer (21.8 KB on 16-bit, L1-cached).
    std::vector<uint64_t> scan_plane;
    uint64_t crt_word_acc = 0;
    bool disp_dirty = false;
    bool disp_written_in_frame = false;
    bool quiescent_frame_seen = false;
    int  quiescent_fields = 0;
    bool vsync_rose = false;
    uint64_t last_latch_cycle = 0;
    uint64_t frames_scanned = 0;
    uint64_t scanned_words = 0;
    uint64_t scan_mismatches = 0;
    int crt_row = 0;
    int crt_col = 0;
    int crt_lines_in_field = 0;
    int crt_field = 0;
    bool crt_interlaced = false;
    int hs_dots = 0;
    bool crt_in_row = false;

    SdlMachine()
        : scan_plane(PLANE_U64, 0ull) {
        top.ps2_clk = 1;
        top.ps2_data = 1;
        top.mx_a = 0;  top.mx_b = 0;
        top.my_a = 0;  top.my_b = 0;
        top.m_btn = 0;
        top.disk_blocks = 0;
        top.disk_rdata = 0;
        top.disk_rvalid = 1;
        top.tx_ready = 1;
        top.rx_valid = 0;
        top.rx_data = 0;
    }

    bool load_hex(const char *path, bool rom_only) {
        FILE *f = fopen(path, "r");
        if (!f) { perror(path); return false; }
        size_t limit = rom_only ? KROM_LIMIT : MEM_BYTES;
        if (limit > MEM_BYTES) limit = MEM_BYTES;
        std::vector<uint8_t> bytes(MEM_BYTES, 0);
        char line[128];
        for (size_t at = 0; fgets(line, sizeof line, f) && at + 4 <= limit;) {
            if (!((line[0] >= '0' && line[0] <= '9') ||
                  (line[0] >= 'a' && line[0] <= 'f') ||
                  (line[0] >= 'A' && line[0] <= 'F')))
                continue;
            uint32_t v = (uint32_t)strtoul(line, nullptr, 16);
            bytes[at + 0] = (uint8_t)(v & 0xff);
            bytes[at + 1] = (uint8_t)((v >> 8) & 0xff);
            bytes[at + 2] = (uint8_t)((v >> 16) & 0xff);
            bytes[at + 3] = (uint8_t)((v >> 24) & 0xff);
            at += 4;
        }
        fclose(f);

        const size_t cb = W / 8;
        for (size_t i = 0; i < CELLS; i++) {
            uint64_t cell = 0;
            for (size_t b = 0; b < cb; b++)
                cell |= (uint64_t)bytes[i * cb + b] << (8 * b);
            top.rootp->SOC_SYM(mem__DOT__m)[i] =
                (decltype(top.rootp->SOC_SYM(mem__DOT__m)[0]))cell;
        }
        return true;
    }

    bool load_disks(const char *spec) {
        if (!spec || !spec[0] || !strcmp(spec, "-")) return true;
        for (std::string rest = spec; !rest.empty();) {
            size_t comma = rest.find(',');
            std::string path = rest.substr(0, comma);
            rest = (comma == std::string::npos) ? "" : rest.substr(comma + 1);
            FILE *f = fopen(path.c_str(), "rb");
            if (!f) { perror(path.c_str()); return false; }
            fseek(f, 0, SEEK_END);
            std::vector<uint8_t> img((size_t)ftell(f));
            rewind(f);
            if (!img.empty() && fread(img.data(), 1, img.size(), f) != img.size()) {
                perror(path.c_str());
                fclose(f);
                return false;
            }
            fclose(f);
            disks.push_back(std::move(img));
            disk_paths.push_back(path);
        }
        cached_disk_key = 0xFFFFFFFFu;
        return true;
    }

    bool save_disk0() {
        if (!disk0_dirty || disks.empty()) return true;
        FILE *f = fopen(disk_paths[0].c_str(), "wb");
        if (!f) { perror(disk_paths[0].c_str()); return false; }
        bool ok = fwrite(disks[0].data(), 1, disks[0].size(), f) == disks[0].size();
        fclose(f);
        if (ok) disk0_dirty = false;
        return ok;
    }

    void reset() {
        top.rst = 1;
        for (int i = 0; i < CLK_DIV + 1; i++) {
            top.clk = 0;  top.eval();
            top.clk = 1;  top.eval();
        }
        top.rst = 0;
        cycles = 0;
        pub_cycles.store(0, std::memory_order_relaxed);
        pub_interlaced.store(false, std::memory_order_relaxed);
        pub_halted.store(false, std::memory_order_relaxed);
        crt_row = 0;
        crt_col = 0;
        crt_word_acc = 0;
        crt_lines_in_field = 0;
        crt_field = 0;
        crt_interlaced = false;
        hs_dots = 0;
        quiescent_fields = 0;
        crt_in_row = false;
    }

#ifdef TOP_ULA
    static const int MOUSE_STEP = 64;
    static const int QUIET_WANT = 6000 * CLK_DIV;
    static const int HOLD_WANT  = 24000 * CLK_DIV;
#else
    static const int MOUSE_STEP = 16;
    static const int QUIET_WANT = 16 * CLK_DIV;
    static const int HOLD_WANT  = 96 * CLK_DIV;
#endif

    static int to_hw_axis(int p, int span) {
        if (p < 0) p = 0;
        if (p >= span) p = span - 1;
        int t = ((p * 32768 + span - 1) / span + (MOUSE_STEP - 1)) & ~(MOUSE_STEP - 1);
        if (t < 0) t = 0;
        if (t > 32768 - MOUSE_STEP) t = 32768 - MOUSE_STEP;
        return t;
    }

    // enqueue_key runs on the main UI thread and pushes full PS/2 Set-2 make
    // or break byte sequences into ps2_ring without locks.
    void enqueue_key(SDL_Scancode sc, bool down, bool repeat) {
        bool ext = false;
        uint8_t code = sdl_to_ps2(sc, ext);
        if (!code) return;
        bool is_mod = (sc == SDL_SCANCODE_LSHIFT || sc == SDL_SCANCODE_RSHIFT ||
                       sc == SDL_SCANCODE_LCTRL  || sc == SDL_SCANCODE_RCTRL);
        if (repeat && (!down || is_mod)) return;
        if (ps2_ring.free_slots() < 3) return;
        if (ext) ps2_ring.push(0xe0);
        if (!down) ps2_ring.push(0xf0);
        ps2_ring.push(code);
    }

    void start_ps2() {
        uint8_t b = 0;
        if (!ps2_ring.pop(b)) return;
        int par = 1;
        for (int i = 0; i < 8; i++) par ^= (b >> i) & 1;
        ps2_bits[0] = 0;
        for (int i = 0; i < 8; i++) ps2_bits[1 + i] = (b >> i) & 1;
        ps2_bits[9] = par;
        ps2_bits[10] = 1;
        ps2_bit_idx = 0;
        ps2_phase = 0;
        ps2_timer = 16 * CLK_DIV;
        ps2_active = true;
        top.ps2_data = ps2_bits[0];
        top.ps2_clk = 1;
    }

    void advance_ps2() {
        ps2_phase++;
        if (ps2_phase == 1) {
            top.ps2_clk = 0;
            ps2_timer = 16 * CLK_DIV;
        } else if (ps2_phase == 2) {
            top.ps2_clk = 1;
            ps2_timer = 16 * CLK_DIV;
        } else if (ps2_phase == 3) {
            ps2_bit_idx++;
            if (ps2_bit_idx < 11) {
                ps2_phase = 0;
                top.ps2_data = ps2_bits[ps2_bit_idx];
                ps2_timer = 16 * CLK_DIV;
            } else {
                ps2_phase = 4;
                top.ps2_data = 1;
                top.ps2_clk = 1;
                ps2_timer = 48 * CLK_DIV;
            }
        } else {
            ps2_active = false;
        }
    }

    void step_mouse() {
        static const int GRAY[4] = {0, 1, 3, 2};
        if (btn_hold > 0) btn_hold--;
        MouseBtn front_btn = {};
        bool have_btn = btn_ring.peek(front_btn);
        int gx = have_btn ? front_btn.tx : live_tx.load(std::memory_order_relaxed);
        int gy = have_btn ? front_btn.ty : live_ty.load(std::memory_order_relaxed);
        if (hw_x == gx && hw_y == gy) {
            step_burst = 0;
            if (have_btn && btn_hold == 0 && mouse_quiet >= QUIET_WANT) {
                top.m_btn = front_btn.down ? 1 : 0;
                btn_ring.drop();
                btn_hold = HOLD_WANT;
                mouse_quiet = 0;
            } else if (mouse_quiet < QUIET_WANT * 2) {
                mouse_quiet++;
            }
            return;
        }
        mouse_quiet = 0;
        if (--mouse_div > 0) return;
        if (hw_x != gx) {
            int dir = (gx > hw_x) ? 1 : -1;
            qx_phase = (qx_phase + dir) & 3;
            hw_x += dir * MOUSE_STEP;
            top.mx_a = (GRAY[qx_phase] >> 1) & 1;
            top.mx_b = GRAY[qx_phase] & 1;
        }
        if (hw_y != gy) {
            int dir = (gy > hw_y) ? 1 : -1;
            qy_phase = (qy_phase + dir) & 3;
            hw_y += dir * MOUSE_STEP;
            top.my_a = (GRAY[qy_phase] >> 1) & 1;
            top.my_b = GRAY[qy_phase] & 1;
        }
        step_burst++;
#ifdef TOP_ULA
        mouse_div = 1200 * CLK_DIV;
#else
        if (step_burst >= 32) {
            step_burst = 0;
            mouse_div = 14 * CLK_DIV;
        } else {
            mouse_div = 6 * CLK_DIV;
        }
#endif
    }

    void update_disk_inputs() {
        uint32_t key = ((uint32_t)top.disk_blk << 16) | (uint32_t)top.disk_word;
        if (key != cached_disk_key) {
            cached_disk_key = key;
            size_t drv = (top.disk_blk >> 12) & 15;
            size_t blk = top.disk_blk & 0xfff;
            cached_disk_blocks = (drv < disks.size()) ? (uint16_t)(disks[drv].size() / DISK_BLOCK) : 0;
            size_t off = blk * DISK_BLOCK + (size_t)top.disk_word * 2;
            uint16_t w = 0;
            if (drv < disks.size() && off + 1 < disks[drv].size())
                w = (uint16_t)(disks[drv][off] | (disks[drv][off + 1] << 8));
            cached_disk_rdata = w;
        }
        top.disk_blocks = cached_disk_blocks;
        top.disk_rdata = cached_disk_rdata;
        if (disk_word_rate == 0 || disk_word_rate >= sim_hz) {
            top.disk_rvalid = 1;
        } else {
            top.disk_rvalid = (top.disk_rd && disk_word_ready) ? 1 : 0;
        }
    }

    void step() {
        if (ps2_active) {
            if (--ps2_timer <= 0) advance_ps2();
        } else if (!ps2_ring.empty()) {
            start_ps2();
        }
        step_mouse();

        top.tx_ready = 1;
        uint8_t rx_byte = 0;
        bool have_rx = uart_rx_ring.peek(rx_byte);
        top.rx_valid = have_rx ? 1 : 0;
        top.rx_data  = have_rx ? rx_byte : 0;

        update_disk_inputs();
        uint16_t blk0 = top.disk_blk, word0 = top.disk_word;
        uint8_t rd0 = top.disk_rd;
        top.clk = 0;
        top.eval();
        if (top.disk_blk != blk0 || top.disk_word != word0 || top.disk_rd != rd0) {
            update_disk_inputs();
            top.eval();
        }

        if (top.disk_we) {
            size_t drv = (top.disk_blk >> 12) & 15;
            size_t blk = top.disk_blk & 0xfff;
            size_t off = blk * DISK_BLOCK + (size_t)top.disk_word * 2;
            if (drv == 0 && !disks.empty() && blk < 1024) {
                if (disks[0].size() < (blk + 1) * DISK_BLOCK)
                    disks[0].resize((blk + 1) * DISK_BLOCK, 0);
                disks[0][off]     = (uint8_t)(top.disk_wdata & 0xff);
                disks[0][off + 1] = (uint8_t)((top.disk_wdata >> 8) & 0xff);
                disk0_dirty = true;
                cached_disk_key = 0xFFFFFFFFu;
            }
        }

        if (top.tx_valid) uart_tx_ring.push((uint8_t)top.tx_data);
        if (top.rx_ready && have_rx) uart_rx_ring.drop();

        bool we_now      = top.rootp->SOC_SYM(we) != 0;
        size_t waddr_now = (size_t)top.rootp->SOC_SYM(waddr) & (CELLS - 1);
        int  vs_prev     = top.vsync;
        int  hs_prev     = top.hsync;
#ifdef TOP_ULA
        bool polled      = top.rootp->soc_ula__DOT__key_polled != 0;
#else
        bool vreq_now    = top.rootp->soc__DOT__vreq != 0;
        int  vy_now      = top.rootp->soc__DOT__video__DOT__vy;
        int  col_now     = top.rootp->soc__DOT__video__DOT__hx >> LOGW;
        uint64_t expected_vword = 0;
        if (vreq_now && vy_now >= 0 && vy_now < DISP_H && col_now >= 0 && col_now < (DISP_W / W)) {
            size_t cidx = ((size_t)DISP_BASE + (size_t)vy_now * (DISP_W / W) + (size_t)col_now) & (CELLS - 1);
            expected_vword = (uint64_t)top.rootp->soc__DOT__mem__DOT__m[cidx];
        }
        bool cpu_ready   = top.rootp->SOC_SYM(cpu__DOT__ready) != 0;
        bool cpu_a_ok    = top.rootp->SOC_SYM(cpu__DOT__a_ok) != 0;
        uint16_t cpu_ins = top.rootp->SOC_SYM(cpu__DOT__ins);
        uint64_t cpu_in  = (uint64_t)top.rootp->SOC_SYM(cpu__DOT__in_ctl);
        bool polled      = cpu_ready && cpu_a_ok &&
                           ((cpu_ins & 0xe0f0u) == 0x60f0u) &&
                           (cpu_in == 0xe0u || cpu_in == 0xe1u);
#endif

        top.clk = 1;
        top.eval();
        cycles++;

        if (we_now && waddr_now >= (size_t)DISP_BASE && waddr_now < (size_t)DISP_BASE + DISP_CELLS) {
            disp_dirty = true;
            disp_written_in_frame = true;
        }

        if (disk_word_rate > 0 && disk_word_rate < sim_hz) {
            if (!top.disk_rd) {
                disk_acc = 0;
                disk_word_ready = false;
            } else {
                if (prev_disk_rd && top.disk_word != prev_disk_word)
                    disk_word_ready = false;
                if (!disk_word_ready) {
                    disk_acc += disk_word_rate;
                    if (disk_acc >= sim_hz) {
                        disk_acc -= sim_hz;
                        disk_word_ready = true;
                    }
                }
            }
            prev_disk_rd = top.disk_rd != 0;
            prev_disk_word = top.disk_word;
        }

#ifdef TOP_ULA
        if (!hs_prev && top.hsync) {
            if (hs_dots > 800) crt_interlaced = true;
            hs_dots = 1;
        } else {
            hs_dots++;
        }
        if ((int)top.csync_n != (int)(!(top.hsync ^ top.vsync))) scan_mismatches++;

        if (top.vde) {
            if (!crt_in_row) {
                crt_in_row = true;
                crt_col = 0;
                crt_word_acc = 0;
            }
            if (top.vid_px) crt_word_acc |= (1ull << (crt_col & 63));
            if ((crt_col & 63) == 63) {
                if (crt_row < DISP_H && (crt_col >> 6) < ROW_U64)
                    scan_plane[(size_t)crt_row * ROW_U64 + (size_t)(crt_col >> 6)] = crt_word_acc;
                crt_word_acc = 0;
            }
            crt_col++;
        } else if (crt_in_row) {
            crt_in_row = false;
            if (crt_col != DISP_W) scan_mismatches++;
            crt_lines_in_field++;
            crt_row += crt_interlaced ? 2 : 1;
        }
        vsync_rose = (!vs_prev && top.vsync);
        if (vsync_rose) {
            bool odd_vs = (top.hsync != 0);
            if (odd_vs) crt_interlaced = true;
            pub_interlaced.store(crt_interlaced, std::memory_order_relaxed);
            int want_lines = crt_interlaced ? (DISP_H / 2) : DISP_H;
            if (frames_scanned > 0 && crt_lines_in_field != want_lines) scan_mismatches++;
            crt_field = odd_vs ? 1 : 0;
            crt_row = crt_field;
            crt_lines_in_field = 0;
            crt_in_row = false;
            memcpy(crt_triple.back(), scan_plane.data(), PLANE_U64 * sizeof(uint64_t));
            crt_triple.publish();
            frames_scanned++;
            if (disp_written_in_frame) quiescent_fields = 0;
            else                       quiescent_fields++;
            quiescent_frame_seen = (quiescent_fields >= (crt_interlaced ? 2 : 1));
            disp_written_in_frame = false;
            if (disp_dirty && quiescent_fields >= (crt_interlaced ? 4 : 2)) {
                memcpy(coh_triple.back(), scan_plane.data(), PLANE_U64 * sizeof(uint64_t));
                coh_triple.publish();
                disp_dirty = false;
            }
        }
#else
        (void)hs_prev;
        if (vreq_now && vy_now >= 0 && vy_now < DISP_H && col_now >= 0 && col_now < (DISP_W / W)) {
            uint64_t word = (uint64_t)top.rootp->soc__DOT__vdata;
            if (word != expected_vword) scan_mismatches++;
            const int cells_per_u64 = 64 / W;
            size_t idx = (size_t)vy_now * ROW_U64 + (size_t)(col_now / cells_per_u64);
            if (W >= 64) {
                scan_plane[idx] = word;
            } else {
                const int wbits = (W < 64) ? W : 0;
                int sh = (col_now % cells_per_u64) * wbits;
                uint64_t mask = ((1ull << wbits) - 1ull) << sh;
                scan_plane[idx] = (scan_plane[idx] & ~mask) | ((word << sh) & mask);
            }
            scanned_words++;
        }
        vsync_rose = (!vs_prev && top.vsync);
        if (vsync_rose) {
            memcpy(crt_triple.back(), scan_plane.data(), PLANE_U64 * sizeof(uint64_t));
            crt_triple.publish();
            frames_scanned++;
            if (disp_written_in_frame) quiescent_fields = 0;
            else                       quiescent_fields++;
            quiescent_frame_seen = !disp_written_in_frame;
            disp_written_in_frame = false;
            if (disp_dirty && quiescent_fields >= 2) {
                memcpy(coh_triple.back(), scan_plane.data(), PLANE_U64 * sizeof(uint64_t));
                coh_triple.publish();
                disp_dirty = false;
            }
        }
#endif
        if (polled && disp_dirty && (cycles - last_latch_cycle >= sim_hz / 256)) {
            last_latch_cycle = cycles;
            disp_dirty = false;
            latch_coherent_into(coh_triple.back());
            coh_triple.publish();
        }
    }

    void latch_coherent_into(uint64_t *dst) const {
        const int stride = DISP_W / W;
        const int cells_per_u64 = 64 / W;
        for (int y = 0; y < DISP_H; y++) {
            uint64_t *drow = &dst[(size_t)y * ROW_U64];
            size_t base = (size_t)DISP_BASE + (size_t)y * stride;
            for (int u = 0; u < ROW_U64; u++) {
                uint64_t acc = 0;
                for (int k = 0; k < cells_per_u64; k++) {
                    uint64_t w = (uint64_t)top.rootp->SOC_SYM(mem__DOT__m)[(base + u * cells_per_u64 + k) & (CELLS - 1)];
                    if (W < 64) {
                        const int wbits = (W < 64) ? W : 0;
                        w &= ((1ull << wbits) - 1ull);
                    }
                    acc |= (w << (k * W));
                }
                drow[u] = acc;
            }
        }
    }

    void publish_coherent() {
        latch_coherent_into(coh_triple.back());
        coh_triple.publish();
    }
};

// drain_uart_tx runs on the main thread (or single-threaded selftest) so
// stdout syscalls never execute on the Verilator worker thread.
static void drain_uart_tx(SdlMachine &m, bool echo_stdout) {
    uint8_t out_buf[512];
    size_t n = 0;
    uint8_t ch = 0;
    while (m.uart_tx_ring.pop(ch)) {
        if (m.console_log.size() > 65536) m.console_log.erase(0, 32768);
        m.console_log.push_back((char)ch);
        if (echo_stdout) {
            out_buf[n++] = ch;
            if (n == sizeof(out_buf)) {
                fwrite(out_buf, 1, n, stdout);
                n = 0;
            }
        }
    }
    if (echo_stdout && n > 0) {
        fwrite(out_buf, 1, n, stdout);
        fflush(stdout);
    }
}

static void poll_stdin(SdlMachine &m) {
    struct pollfd pfd;
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    while (poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN)) {
        uint8_t buf[64];
        ssize_t n = read(STDIN_FILENO, buf, sizeof buf);
        if (n <= 0) break;
        for (ssize_t i = 0; i < n; i++) {
            uint8_t c = buf[i];
            if (c == '\n') c = '\r';
            m.uart_rx_ring.push(c);
        }
    }
}

static void map_window_xy(SDL_Window *win, int wx, int wy, int &lx, int &ly) {
    int ww = DISP_W, wh = DISP_H;
    SDL_GetWindowSize(win, &ww, &wh);
    if (ww < 1) ww = 1;
    if (wh < 1) wh = 1;
    lx = (wx * DISP_W) / ww;
    ly = (wy * DISP_H) / wh;
}

static void apply_texture_scale_mode(SDL_Texture *tex, PhosphorMode pm) {
    if (!tex) return;
    SDL_SetTextureScaleMode(tex, (pm == PHOS_DIGITAL) ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
}

static void update_window_title(SDL_Window *win, bool interlaced, const CrtDisplay &crt,
                                double mhz, double actual_mhz, bool rom_only) {
    char title[224];
#ifdef TOP_ULA
    const char *kind = interlaced ? "hexaforth 1979 ULA RS-170 525i" : "hexaforth 1979 ULA";
#else
    (void)interlaced;
    const char *kind = "hexaforth Verilog";
#endif
    char phos_tag[48] = "";
    if (crt.phosphor != PHOS_DIGITAL)
        snprintf(phos_tag, sizeof phos_tag, ", %s [F11]", phosphor_name(crt.phosphor));

    char clk_tag[64];
    if (mhz > 0.0 && actual_mhz > 0.0) {
        int pct = (int)((actual_mhz / mhz) * 100.0 + 0.5);
        if (pct >= 98 && pct <= 102)
            snprintf(clk_tag, sizeof clk_tag, "%.3g MHz", mhz);
        else
            snprintf(clk_tag, sizeof clk_tag, "%.2f/%.3g MHz [%d%%]", actual_mhz, mhz, pct);
    } else if (mhz > 0.0) {
        snprintf(clk_tag, sizeof clk_tag, "%.3g MHz", mhz);
    } else if (actual_mhz > 0.0) {
        snprintf(clk_tag, sizeof clk_tag, "%.2f MHz unthrottled", actual_mhz);
    } else {
        snprintf(clk_tag, sizeof clk_tag, "unthrottled");
    }

    snprintf(title, sizeof title, "%s (%d-bit, %dx%d, %s%s%s%s)",
             kind, W, DISP_W, DISP_H, clk_tag,
             rom_only ? ", ROM boot" : "",
             phos_tag,
             crt.raw_crt ? ", raw CRT [F12]" : "");
    SDL_SetWindowTitle(win, title);
}

static void handle_sdl_events(SdlMachine &m, CrtDisplay &crt, SDL_Window *win, SDL_Texture *tex,
                              bool interlaced, double mhz, double actual_mhz, bool rom_only) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_QUIT:
                g_quit.store(true, std::memory_order_relaxed);
                break;
            case SDL_KEYDOWN:
                if (ev.key.keysym.scancode == SDL_SCANCODE_F11 && !ev.key.repeat) {
                    crt.phosphor = (PhosphorMode)(((int)crt.phosphor + 1) & 3);
                    crt.phos_primed = false;
                    crt.digital_dirty = true;
                    apply_texture_scale_mode(tex, crt.phosphor);
                    update_window_title(win, interlaced, crt, mhz, actual_mhz, rom_only);
                    break;
                }
                if (ev.key.keysym.scancode == SDL_SCANCODE_F12 && !ev.key.repeat) {
                    crt.raw_crt = !crt.raw_crt;
                    crt.digital_dirty = true;
                    update_window_title(win, interlaced, crt, mhz, actual_mhz, rom_only);
                    break;
                }
                m.enqueue_key(ev.key.keysym.scancode, true, ev.key.repeat != 0);
                break;
            case SDL_KEYUP:
                if (ev.key.keysym.scancode == SDL_SCANCODE_F11 ||
                    ev.key.keysym.scancode == SDL_SCANCODE_F12) break;
                m.enqueue_key(ev.key.keysym.scancode, false, false);
                break;
            case SDL_MOUSEMOTION: {
                int lx = 0, ly = 0;
                map_window_xy(win, ev.motion.x, ev.motion.y, lx, ly);
                m.live_tx.store(SdlMachine::to_hw_axis(lx, DISP_W), std::memory_order_relaxed);
                m.live_ty.store(SdlMachine::to_hw_axis(ly, DISP_H), std::memory_order_relaxed);
                break;
            }
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    int lx = 0, ly = 0;
                    map_window_xy(win, ev.button.x, ev.button.y, lx, ly);
                    int tx = SdlMachine::to_hw_axis(lx, DISP_W);
                    int ty = SdlMachine::to_hw_axis(ly, DISP_H);
                    m.live_tx.store(tx, std::memory_order_relaxed);
                    m.live_ty.store(ty, std::memory_order_relaxed);
                    m.btn_ring.push({tx, ty, ev.type == SDL_MOUSEBUTTONDOWN});
                }
                break;
            default:
                break;
        }
    }
}

// run_sim_worker dedicates a performance core to Verilator stepping and its
// optional cycle governor without display math, Metal calls or I/O syscalls.
static void run_sim_worker(SdlMachine *m, double mhz) {
#ifdef __APPLE__
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
    const uint64_t perf_hz = SDL_GetPerformanceFrequency();
    const uint64_t gov_cycles = 256ull * CLK_DIV;
    const double gov_ticks_f = (mhz > 0.0)
        ? (256.0 * (double)perf_hz / (mhz * 1000000.0))
        : 0.0;
    double next_tick_f = (double)SDL_GetPerformanceCounter();

    while (!g_quit.load(std::memory_order_relaxed) && !m->top.halted) {
        for (uint64_t i = 0; i < gov_cycles && !m->top.halted; i++)
            m->step();
        m->pub_cycles.store(m->cycles, std::memory_order_relaxed);

        if (mhz > 0.0) {
            next_tick_f += gov_ticks_f;
            uint64_t target = (uint64_t)next_tick_f;
            uint64_t now = SDL_GetPerformanceCounter();
            if (now < target) {
                while (!g_quit.load(std::memory_order_relaxed)) {
                    now = SDL_GetPerformanceCounter();
                    if (now >= target) break;
                    uint64_t rem_us = (target - now) * 1000000ull / perf_hz;
                    if (rem_us > 500) usleep(200);
                }
            } else if (now - target > perf_hz / 50) {
                next_tick_f = (double)now;
            }
        }
    }
    if (m->top.halted) {
#ifdef TOP_ULA
        for (int i = 0; i < 8000 * CLK_DIV; i++) m->step();
#endif
        m->pub_cycles.store(m->cycles, std::memory_order_relaxed);
        m->pub_halted.store(true, std::memory_order_release);
    }
}

static void push_mouse_click(int x, int y, int scale) {
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_MOUSEMOTION;
    ev.motion.x = x * scale;
    ev.motion.y = y * scale;
    SDL_PushEvent(&ev);

    memset(&ev, 0, sizeof ev);
    ev.type = SDL_MOUSEBUTTONDOWN;
    ev.button.button = SDL_BUTTON_LEFT;
    ev.button.state = SDL_PRESSED;
    ev.button.x = x * scale;
    ev.button.y = y * scale;
    SDL_PushEvent(&ev);

    memset(&ev, 0, sizeof ev);
    ev.type = SDL_MOUSEBUTTONUP;
    ev.button.button = SDL_BUTTON_LEFT;
    ev.button.state = SDL_RELEASED;
    ev.button.x = x * scale;
    ev.button.y = y * scale;
    SDL_PushEvent(&ev);
}

static void push_sdl_key(SDL_Scancode sc, bool down) {
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    ev.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    ev.key.keysym.scancode = sc;
    SDL_PushEvent(&ev);
}

int main(int argc, char **argv) {
    bool rom_only = false;
    bool selftest = false;
    bool raw_crt = false;
    int bench_ms = 0;
    PhosphorMode phosphor = PHOS_DIGITAL;
    int scale = 1;
    double mhz = (double)MSEC / 1000.0;
    double disk_kbps = 40.0;

    int argi = 1;
    while (argi < argc && argv[argi][0] == '-') {
        if (!strcmp(argv[argi], "--rom")) {
            rom_only = true;
            argi++;
        } else if (!strcmp(argv[argi], "--selftest")) {
            selftest = true;
            argi++;
        } else if (!strcmp(argv[argi], "--raw-crt")) {
            raw_crt = true;
            argi++;
        } else if (!strcmp(argv[argi], "--bench-ms") && argi + 1 < argc) {
            bench_ms = atoi(argv[argi + 1]);
            argi += 2;
        } else if (!strcmp(argv[argi], "--phosphor") && argi + 1 < argc) {
            const char *pm = argv[argi + 1];
            if (!strcmp(pm, "p39") || !strcmp(pm, "green"))        phosphor = PHOS_P39;
            else if (!strcmp(pm, "p4") || !strcmp(pm, "white"))    phosphor = PHOS_P4;
            else if (!strcmp(pm, "p3") || !strcmp(pm, "amber"))    phosphor = PHOS_P3;
            else if (!strcmp(pm, "digital") || !strcmp(pm, "off")) phosphor = PHOS_DIGITAL;
            else {
                fprintf(stderr, "unknown phosphor mode: %s (use digital, p39, p4 or p3)\n", pm);
                return 2;
            }
            argi += 2;
        } else if (!strcmp(argv[argi], "--scale") && argi + 1 < argc) {
            scale = atoi(argv[argi + 1]);
            if (scale < 1) scale = 1;
            argi += 2;
        } else if (!strcmp(argv[argi], "--mhz") && argi + 1 < argc) {
            mhz = atof(argv[argi + 1]);
            argi += 2;
        } else if (!strcmp(argv[argi], "--disk") && argi + 1 < argc) {
            disk_kbps = atof(argv[argi + 1]);
            argi += 2;
        } else {
            fprintf(stderr, "unknown option: %s\n", argv[argi]);
            return 2;
        }
    }
    if (argc - argi != 2) {
        fprintf(stderr, "usage: tb_sdl [--rom] [--scale N] [--mhz MHZ] [--disk KBPS] "
                        "[--raw-crt] [--phosphor MODE] [--bench-ms MS] [--selftest] "
                        "IMAGE.hex DISKS\n");
        return 2;
    }
    const char *image_path = argv[argi];
    const char *disks_spec = argv[argi + 1];

    SdlMachine *m = new SdlMachine;
    CrtDisplay *crt = new CrtDisplay;
    crt->raw_crt = raw_crt;
    crt->phosphor = phosphor;
    if (mhz > 0.0) m->sim_hz = (uint64_t)(mhz * 1000000.0 * (double)CLK_DIV);
    if (disk_kbps > 0.0) m->disk_word_rate = (uint64_t)(disk_kbps * 512.0);
    if (!m->load_hex(image_path, rom_only)) return 2;
    if (!m->load_disks(disks_spec)) return 2;

    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 2;
    }

    SDL_Window *win = SDL_CreateWindow(
        "hexaforth Verilog",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        DISP_W * scale, DISP_H * scale,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 2;
    }
    update_window_title(win, false, *crt, mhz, 0.0, rom_only);

    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 2;
    }
    SDL_SetRenderDrawColor(ren, 16, 20, 24, 255);

    SDL_Texture *tex = SDL_CreateTexture(
        ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, CRT_W, CRT_H);
    if (!tex) {
        fprintf(stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError());
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 2;
    }
    apply_texture_scale_mode(tex, crt->phosphor);
    SDL_ShowCursor(SDL_DISABLE);
    SDL_UpdateTexture(tex, nullptr,
                      crt->build_present_texture(crt->active_plane(m->crt_triple, m->coh_triple)),
                      CRT_W * (int)sizeof(uint32_t));
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, nullptr, nullptr);
    SDL_RenderPresent(ren);

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    if (!selftest && bench_ms <= 0) setup_tty();

    m->reset();
#ifdef TOP_ULA
    if (!selftest && bench_ms <= 0) m->top.rootp->soc_ula__DOT__boot_log = 1;
#endif

    if (selftest) {
        int phase = 0;
        int ctrl_q_sent = 0;
        std::vector<uint64_t> snap;
        long bar_ink = 0;
        long mismatch = 0;
        long moved_px = 0;
        uint64_t phase_at = 0;
        uint64_t phase_frames = 0;

#ifdef TOP_ULA
        const uint64_t max_self_cycles = 160000000ull * CLK_DIV;
        const uint64_t ctrl_q_wait     = 1500000ull * CLK_DIV;
        const uint64_t settle_min      = 24000000ull * CLK_DIV;
#else
        const uint64_t max_self_cycles = 120000000ull * CLK_DIV;
        const uint64_t ctrl_q_wait     = 400000ull * CLK_DIV;
        const uint64_t settle_min      = 0;
#endif
        while (!g_quit.load(std::memory_order_relaxed) && !m->top.halted && m->cycles < max_self_cycles) {
            const uint64_t need_frames = m->crt_interlaced ? 4 : 3;
            for (int i = 0; i < 4000 * CLK_DIV && !m->top.halted; i++) {
                m->step();
                if (phase == 1 && m->vsync_rose &&
                    m->frames_scanned >= phase_frames + need_frames &&
                    m->cycles - phase_at >= settle_min &&
                    (m->quiescent_frame_seen || m->cycles - phase_at >= 30000000ull * CLK_DIV))
                    break;
            }
            drain_uart_tx(*m, false);
            handle_sdl_events(*m, *crt, win, tex, m->crt_interlaced, mhz, 0.0, rom_only);
            crt->pull_planes(m->crt_triple, m->coh_triple);
            if (crt->digital_dirty) {
                crt->digital_dirty = false;
                const uint64_t *plane = crt->active_plane(m->crt_triple, m->coh_triple);
                if (crt->phosphor != PHOS_DIGITAL)
                    crt->excite_phosphor(plane, m->crt_interlaced, (int)(m->frames_scanned & 1u));
                const uint32_t *src = crt->build_present_texture(plane);
                SDL_UpdateTexture(tex, nullptr, src, CRT_W * (int)sizeof(uint32_t));
                SDL_RenderClear(ren);
                SDL_RenderCopy(ren, tex, nullptr, nullptr);
                SDL_RenderPresent(ren);
            }

#ifdef TOP_ULA
            const uint64_t click_wait = 2500000ull * CLK_DIV;
#else
            const uint64_t click_wait = 600000ull * CLK_DIV;
#endif
            if (phase == 0 && m->console_log.find("desktop\r\n") != std::string::npos) {
                phase = 1;
                phase_at = m->cycles;
                phase_frames = m->frames_scanned;
            } else if (phase == 1 && m->vsync_rose &&
                       m->frames_scanned >= phase_frames + need_frames &&
                       m->cycles - phase_at >= settle_min &&
                       (m->quiescent_frame_seen || m->cycles - phase_at >= 30000000ull * CLK_DIV)) {
                m->publish_coherent();
                crt->pull_planes(m->crt_triple, m->coh_triple);
                const uint64_t *crt_p = m->crt_triple.front();
                const uint64_t *coh_p = m->coh_triple.front();
                for (int y = 0; y < DISP_H; y++) {
                    for (int x = 0; x < DISP_W; x++) {
                        size_t pidx = (size_t)y * ROW_U64 + (size_t)(x >> 6);
                        int got_crt = (int)((crt_p[pidx] >> (x & 63)) & 1ull);
                        int got_coh = (int)((coh_p[pidx] >> (x & 63)) & 1ull);
                        if (y < 20 && got_crt) bar_ink++;
                        size_t cidx = (size_t)DISP_BASE + (size_t)y * (DISP_W / W) + (size_t)(x / W);
                        uint64_t cell = (uint64_t)m->top.rootp->SOC_SYM(mem__DOT__m)[cidx & (CELLS - 1)];
                        int want = (int)((cell >> (x % W)) & 1u);
                        if (got_crt != want || got_crt != got_coh) mismatch++;
                    }
                }
                mismatch += (long)m->scan_mismatches;
                if (crt->phosphor != PHOS_DIGITAL) {
                    crt->excite_phosphor(coh_p, m->crt_interlaced, 0);
                    crt->excite_phosphor(coh_p, m->crt_interlaced, 1);
                    const uint32_t *ptex = crt->build_present_texture(coh_p);
                    long green_lit = 0;
                    for (size_t i = 0; i < (size_t)CRT_W * CRT_H; i++)
                        if (((ptex[i] >> 8) & 0xffu) > 80u) green_lit++;
                    if (green_lit < 10000) mismatch++;
                }
                snap.assign(crt_p, crt_p + PLANE_U64);
                push_mouse_click(20, 8, scale);
                phase = 2;
                phase_at = m->cycles;
                phase_frames = m->frames_scanned;
            } else if (phase == 2 && m->cycles - phase_at >= click_wait &&
                       m->frames_scanned >= phase_frames + need_frames) {
                crt->pull_planes(m->crt_triple, m->coh_triple);
                const uint64_t *crt_p = m->crt_triple.front();
                for (size_t i = 0; i < PLANE_U64; i++)
                    moved_px += __builtin_popcountll(crt_p[i] ^ snap[i]);
                push_sdl_key(SDL_SCANCODE_LCTRL, true);
                ctrl_q_sent = 0;
                phase = 3;
                phase_at = m->cycles;
            } else if (phase == 3 && m->cycles - phase_at >= ctrl_q_wait) {
                if (ctrl_q_sent < 8) {
                    push_sdl_key(SDL_SCANCODE_Q, true);
                    push_sdl_key(SDL_SCANCODE_Q, false);
                    ctrl_q_sent++;
                    phase_at = m->cycles;
                } else {
                    push_sdl_key(SDL_SCANCODE_LCTRL, false);
                    phase = 4;
                    phase_at = m->cycles;
                }
            } else if (phase == 4 && m->cycles - phase_at >= 1000000ull * CLK_DIV) {
                const char *cmd = "17 5 * .\rbye\r";
                for (const char *p = cmd; *p; p++) m->uart_rx_ring.push((uint8_t)*p);
                phase = 5;
            }
        }
#ifdef TOP_ULA
        if (m->top.halted) {
            for (int i = 0; i < 8000 * CLK_DIV; i++) m->step();
        }
#endif
        drain_uart_tx(*m, false);

        bool ok = m->top.halted && mismatch == 0 && bar_ink > 100 && moved_px > 100 &&
                  m->console_log.find("85  ok") != std::string::npos;
        printf("%s SDL2 Verilog desktop (%d-bit, %dx%d): %llu frames scanned, "
               "%ld mismatches, %ld menu-bar ink px, SDL mouse click changed %ld px, "
               "PS/2 Ctrl+Q exited and computed 85\n",
               ok ? "ok  " : "FAIL", W, DISP_W, DISP_H,
               (unsigned long long)m->frames_scanned, mismatch, bar_ink, moved_px);
        if (!ok) printf("console said:\n%s\n", m->console_log.c_str());

        m->save_disk0();
        SDL_DestroyTexture(tex);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return ok ? 0 : 1;
    }

    // Launch Verilator on its own dedicated performance-core worker thread.
    // The main thread runs SDL events, UART stdio and 59.94 Hz CRT phosphor
    // display updates, sleeping between 2 ms polls so it never competes for
    // Verilator's core.
    const uint64_t perf_hz = SDL_GetPerformanceFrequency();
    const uint64_t start_tick = SDL_GetPerformanceCounter();
    const uint64_t bench_ticks = (bench_ms > 0)
        ? ((uint64_t)bench_ms * perf_hz / 1000ull)
        : 0;
    uint64_t next_crt_tick = start_tick;
    uint64_t rate_tick = start_tick;
    uint64_t rate_cycles = 0;
    double actual_mhz = 0.0;
    bool prev_interlaced = false;
    uint64_t crt_presents = 0;
    const uint64_t crt_field_ticks = (perf_hz * 1001ull) / 60000ull;
    const uint64_t rate_window = perf_hz / 2;

    std::thread sim_thread(run_sim_worker, m, mhz);

    while (!g_quit.load(std::memory_order_relaxed) &&
           !m->pub_halted.load(std::memory_order_acquire)) {
        uint64_t now = SDL_GetPerformanceCounter();
        if (bench_ticks > 0 && (now - start_tick >= bench_ticks)) {
            g_quit.store(true, std::memory_order_relaxed);
            break;
        }

        bool interlaced = m->pub_interlaced.load(std::memory_order_relaxed);
        handle_sdl_events(*m, *crt, win, tex, interlaced, mhz, actual_mhz, rom_only);
        if (bench_ms <= 0) poll_stdin(*m);
        drain_uart_tx(*m, bench_ms <= 0);
        crt->pull_planes(m->crt_triple, m->coh_triple);

        bool title_dirty = false;
        if (interlaced != prev_interlaced) {
            prev_interlaced = interlaced;
            title_dirty = true;
        }
        if (now - rate_tick >= rate_window) {
            uint64_t cyc = m->pub_cycles.load(std::memory_order_relaxed);
            double dt = (double)(now - rate_tick) / (double)perf_hz;
            if (dt > 0.0 && cyc >= rate_cycles)
                actual_mhz = ((double)(cyc - rate_cycles) / (double)CLK_DIV) / (dt * 1e6);
            rate_cycles = cyc;
            rate_tick = now;
            title_dirty = true;
        }
        if (title_dirty)
            update_window_title(win, interlaced, *crt, mhz, actual_mhz, rom_only);

        now = SDL_GetPerformanceCounter();
        if (now >= next_crt_tick) {
            next_crt_tick += crt_field_ticks;
            if (now >= next_crt_tick + crt_field_ticks)
                next_crt_tick = now + crt_field_ticks;
            bool do_present = false;
            const uint64_t *plane = crt->active_plane(m->crt_triple, m->coh_triple);
            if (crt->phosphor != PHOS_DIGITAL) {
                crt->excite_phosphor(plane, interlaced, crt->display_field);
                crt->display_field ^= 1;
                crt->digital_dirty = false;
                do_present = true;
            } else if (crt->digital_dirty) {
                crt->digital_dirty = false;
                do_present = true;
            }
            if (do_present) {
                const uint32_t *src = crt->build_present_texture(plane);
                SDL_UpdateTexture(tex, nullptr, src, CRT_W * (int)sizeof(uint32_t));
                SDL_RenderClear(ren);
                SDL_RenderCopy(ren, tex, nullptr, nullptr);
                SDL_RenderPresent(ren);
                crt_presents++;
            }
        } else {
            uint64_t until_crt_us = (next_crt_tick - now) * 1000000ull / perf_hz;
            useconds_t sleep_us = (until_crt_us > 2000) ? 1500 : (useconds_t)(until_crt_us / 2);
            if (sleep_us >= 200) usleep(sleep_us);
        }
    }

    g_quit.store(true, std::memory_order_relaxed);
    sim_thread.join();
    drain_uart_tx(*m, bench_ms <= 0);

    if (bench_ms > 0) {
        uint64_t end_tick = SDL_GetPerformanceCounter();
        double elapsed = (double)(end_tick - start_tick) / (double)perf_hz;
        uint64_t sys_clks = m->cycles / (uint64_t)CLK_DIV;
        double sim_mhz = (elapsed > 0.0) ? ((double)sys_clks / (elapsed * 1e6)) : 0.0;
        double pct = (mhz > 0.0) ? (100.0 * sim_mhz / mhz) : 0.0;
        printf("bench: %.3f MHz simulated (%.1f%% of %.4g MHz target, %llu sys clocks in %.3f s, %llu CRT fields presented)\n",
               sim_mhz, pct, mhz, (unsigned long long)sys_clks, elapsed,
               (unsigned long long)crt_presents);
    }

    restore_tty();
    bool saved = (bench_ms > 0) ? true : m->save_disk0();
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return saved ? 0 : 2;
}
