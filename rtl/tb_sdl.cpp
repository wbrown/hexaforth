// tb_sdl.cpp - interactive SDL2 window, PS/2 keyboard, 5-wire quadrature
// mouse, floppy throttle and stdio UART harness for soc.v.
//
//   tb_sdl [--rom] [--scale N] [--mhz MHZ] [--disk KBPS] [--selftest]
//          IMAGE.hex DISKS
//
// Reconstructs the monochrome CRT raster from hf_video.v's scanout reads and
// vsync pulses, translates SDL keyboard scancodes into 11-bit PS/2 Set-2
// frames on ps2_clk and ps2_data, steps 5-wire quadrature Gray-code pulses on
// mx_a, mx_b, my_a, my_b and m_btn from SDL pointer events, bridges terminal
// stdin and stdout to station 1's UART lines, and saves dirty blocks on
// drive 0 when the machine halts or the window closes.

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

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <poll.h>
#include <string>
#include <termios.h>
#include <unistd.h>
#include <vector>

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

static const int LOGW = (W == 64 ? 6 : W == 32 ? 5 : 4);
static const size_t CELLS = (size_t)1 << AB;
static const size_t MEM_BYTES = CELLS * (W / 8);
static const size_t DISP_CELLS = (size_t)DISP_W * DISP_H / W;
static const size_t KROM_LIMIT = 4096;
static const size_t DISK_BLOCK = 1024;

static volatile sig_atomic_t g_quit = 0;
static struct termios g_orig_tio;
static bool g_have_tio = false;

static void restore_tty(void) {
    if (g_have_tio) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_orig_tio);
        g_have_tio = false;
    }
}

static void on_signal(int) {
    g_quit = 1;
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

// Maps SDL scancodes to PS/2 Set-2 bytes matching rtl/hf_ring_kbd.v and
// forth/keymap.fs.  Sets ext = true for 0xe0-prefixed keys.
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

    std::deque<uint8_t> uart_rx;
    std::string console_log;
    bool echo_stdout = true;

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
    std::deque<uint8_t> ps2_q;
    bool ps2_active = false;
    int ps2_bits[11] = {};
    int ps2_bit_idx = 0;
    int ps2_phase = 0;
    int ps2_timer = 0;

    // Non-blocking 5-wire quadrature mouse stepper.
    int qx_phase = 0, qy_phase = 0;
    int hw_x = 0, hw_y = 0;
    int live_tx = 0, live_ty = 0;
    int mouse_div = 0;
    int mouse_quiet = 32 * CLK_DIV;
    int step_burst = 0;
    int btn_hold = 0;
    std::deque<MouseBtn> btn_q;

    // Scanned-out CRT raster buffers (ARGB8888): scan_fb accumulates active
    // scanlines from hf_video.v and swaps into crt_fb on vsync; shown_fb
    // latches DISP_BASE on key/key? ($e0/$e1) like QEMU's ramfb bridge so
    // mid-refresh overlays-off and white fill-rect passes do not strobe.
    std::vector<uint32_t> scan_fb;
    std::vector<uint32_t> crt_fb;
    std::vector<uint32_t> shown_fb;
    bool raw_crt = false;
    bool frame_ready = false;
    bool disp_dirty = false;
    bool disp_written_in_frame = false;
    bool quiescent_frame_seen = false;
    bool vsync_rose = false;
    uint64_t last_latch_cycle = 0;
    uint64_t frames_scanned = 0;
    uint64_t scanned_words = 0;
    uint64_t scan_mismatches = 0;
    int crt_row = 0;
    int crt_col = 0;
    bool crt_in_row = false;

    SdlMachine()
        : scan_fb((size_t)DISP_W * DISP_H, 0xFFFFFFFFu),
          crt_fb((size_t)DISP_W * DISP_H, 0xFFFFFFFFu),
          shown_fb((size_t)DISP_W * DISP_H, 0xFFFFFFFFu) {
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
        crt_row = 0;
        crt_col = 0;
        crt_in_row = false;
    }

#ifdef TOP_ULA
    static const int MOUSE_STEP = 64;
#else
    static const int MOUSE_STEP = 16;
#endif

    static int to_hw_axis(int p, int span) {
        if (p < 0) p = 0;
        if (p >= span) p = span - 1;
        int t = ((p * 32768 + span - 1) / span + (MOUSE_STEP - 1)) & ~(MOUSE_STEP - 1);
        if (t < 0) t = 0;
        if (t > 32768 - MOUSE_STEP) t = 32768 - MOUSE_STEP;
        return t;
    }

    void enqueue_key(SDL_Scancode sc, bool down, bool repeat) {
        bool ext = false;
        uint8_t code = sdl_to_ps2(sc, ext);
        if (!code) return;
        bool is_mod = (sc == SDL_SCANCODE_LSHIFT || sc == SDL_SCANCODE_RSHIFT ||
                       sc == SDL_SCANCODE_LCTRL  || sc == SDL_SCANCODE_RCTRL);
        if (repeat && (!down || is_mod)) return;
        if (ps2_q.size() > 128) return;
        if (ext) ps2_q.push_back(0xe0);
        if (!down) ps2_q.push_back(0xf0);
        ps2_q.push_back(code);
    }

    void step_ps2() {
        if (!ps2_active) {
            if (ps2_q.empty()) return;
            uint8_t b = ps2_q.front();
            ps2_q.pop_front();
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
            return;
        }
        if (--ps2_timer > 0) return;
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
        int gx = btn_q.empty() ? live_tx : btn_q.front().tx;
        int gy = btn_q.empty() ? live_ty : btn_q.front().ty;
        if (hw_x == gx && hw_y == gy) {
            step_burst = 0;
#ifdef TOP_ULA
            const int quiet_want = 6000 * CLK_DIV;
            const int hold_want  = 24000 * CLK_DIV;
#else
            const int quiet_want = 16 * CLK_DIV;
            const int hold_want  = 96 * CLK_DIV;
#endif
            if (!btn_q.empty() && btn_hold == 0 && mouse_quiet >= quiet_want) {
                top.m_btn = btn_q.front().down ? 1 : 0;
                btn_q.pop_front();
                btn_hold = hold_want;
                mouse_quiet = 0;
            } else if (mouse_quiet < quiet_want * 2) {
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
        if (ps2_active || !ps2_q.empty()) step_ps2();
        step_mouse();

        top.tx_ready = 1;
        top.rx_valid = !uart_rx.empty();
        top.rx_data  = uart_rx.empty() ? 0 : uart_rx.front();

        update_disk_inputs();
        uint16_t blk0 = top.disk_blk, word0 = top.disk_word;
        uint8_t rd0 = top.disk_rd;
        top.clk = 0;
        top.eval();
        if (top.disk_blk != blk0 || top.disk_word != word0 || top.disk_rd != rd0) {
            update_disk_inputs();
            top.eval();
        }

        bool rd_now = top.disk_rd != 0;
        uint16_t word_now = top.disk_word;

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

        if (top.tx_valid) {
            char ch = (char)top.tx_data;
            if (console_log.size() > 65536) console_log.erase(0, 32768);
            console_log.push_back(ch);
            if (echo_stdout) {
                putchar((unsigned char)ch);
                fflush(stdout);
            }
        }
        if (top.rx_ready && !uart_rx.empty()) uart_rx.pop_front();

        bool we_now      = top.rootp->SOC_SYM(we) != 0;
        size_t waddr_now = (size_t)top.rootp->SOC_SYM(waddr) & (CELLS - 1);
        int  vs_prev     = top.vsync;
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
        } else {
            (void)rd_now;
            (void)word_now;
        }

#ifdef TOP_ULA
        if (top.vde) {
            if (!crt_in_row) { crt_in_row = true; crt_col = 0; }
            if (crt_row < DISP_H && crt_col < DISP_W)
                scan_fb[(size_t)crt_row * DISP_W + (size_t)crt_col] =
                    top.vid_px ? 0xFF000000u : 0xFFFFFFFFu;
            crt_col++;
        } else if (crt_in_row) {
            crt_in_row = false;
            if (crt_col != DISP_W) scan_mismatches++;
            crt_row++;
        }
        vsync_rose = (!vs_prev && top.vsync);
        if (vsync_rose) {
            if (frames_scanned > 0 && crt_row != DISP_H) scan_mismatches++;
            crt_row = 0;
            crt_in_row = false;
            crt_fb = scan_fb;
            frames_scanned++;
            quiescent_frame_seen = !disp_written_in_frame;
            disp_written_in_frame = false;
            if (raw_crt) frame_ready = true;
        }
#else
        if (vreq_now && vy_now >= 0 && vy_now < DISP_H && col_now >= 0 && col_now < (DISP_W / W)) {
            uint64_t word = (uint64_t)top.rootp->soc__DOT__vdata;
            if (word != expected_vword) scan_mismatches++;
            uint32_t *row = &scan_fb[(size_t)vy_now * DISP_W + (size_t)col_now * W];
            for (int b = 0; b < W; b++)
                row[b] = ((word >> b) & 1u) ? 0xFF000000u : 0xFFFFFFFFu;
            scanned_words++;
        }
        vsync_rose = (!vs_prev && top.vsync);
        if (vsync_rose) {
            crt_fb = scan_fb;
            frames_scanned++;
            quiescent_frame_seen = !disp_written_in_frame;
            disp_written_in_frame = false;
            if (raw_crt) frame_ready = true;
        }
#endif
        if (!raw_crt && polled && disp_dirty && (cycles - last_latch_cycle >= sim_hz / 256)) {
            last_latch_cycle = cycles;
            disp_dirty = false;
            latch_coherent();
            frame_ready = true;
        }
    }

    void latch_coherent() {
        const int stride = DISP_W / W;
        for (int y = 0; y < DISP_H; y++) {
            uint32_t *row = &shown_fb[(size_t)y * DISP_W];
            size_t base = (size_t)DISP_BASE + (size_t)y * stride;
            for (int col = 0; col < stride; col++) {
                uint64_t word = (uint64_t)top.rootp->SOC_SYM(mem__DOT__m)[(base + col) & (CELLS - 1)];
                for (int b = 0; b < W; b++)
                    row[col * W + b] = ((word >> b) & 1u) ? 0xFF000000u : 0xFFFFFFFFu;
            }
        }
    }
};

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
            m.uart_rx.push_back(c);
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

static void update_window_title(SDL_Window *win, double mhz, bool rom_only, bool raw_crt) {
    char title[160];
#ifdef TOP_ULA
    const char *kind = "hexaforth 1979 ULA";
#else
    const char *kind = "hexaforth Verilog";
#endif
    if (mhz > 0.0)
        snprintf(title, sizeof title, "%s (%d-bit, %dx%d, %.3g MHz%s%s)",
                 kind, W, DISP_W, DISP_H, mhz,
                 rom_only ? ", ROM boot" : "",
                 raw_crt ? ", raw CRT [F12]" : "");
    else
        snprintf(title, sizeof title, "%s (%d-bit, %dx%d, unthrottled%s%s)",
                 kind, W, DISP_W, DISP_H,
                 rom_only ? ", ROM boot" : "",
                 raw_crt ? ", raw CRT [F12]" : "");
    SDL_SetWindowTitle(win, title);
}

static void handle_sdl_events(SdlMachine &m, SDL_Window *win, double mhz, bool rom_only) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_QUIT:
                g_quit = 1;
                break;
            case SDL_KEYDOWN:
                if (ev.key.keysym.scancode == SDL_SCANCODE_F12 && !ev.key.repeat) {
                    m.raw_crt = !m.raw_crt;
                    if (!m.raw_crt) {
                        m.latch_coherent();
                        m.disp_dirty = false;
                    }
                    m.frame_ready = true;
                    update_window_title(win, mhz, rom_only, m.raw_crt);
                    break;
                }
                m.enqueue_key(ev.key.keysym.scancode, true, ev.key.repeat != 0);
                break;
            case SDL_KEYUP:
                if (ev.key.keysym.scancode == SDL_SCANCODE_F12) break;
                m.enqueue_key(ev.key.keysym.scancode, false, false);
                break;
            case SDL_MOUSEMOTION: {
                int lx = 0, ly = 0;
                map_window_xy(win, ev.motion.x, ev.motion.y, lx, ly);
                m.live_tx = SdlMachine::to_hw_axis(lx, DISP_W);
                m.live_ty = SdlMachine::to_hw_axis(ly, DISP_H);
                break;
            }
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    int lx = 0, ly = 0;
                    map_window_xy(win, ev.button.x, ev.button.y, lx, ly);
                    int tx = SdlMachine::to_hw_axis(lx, DISP_W);
                    int ty = SdlMachine::to_hw_axis(ly, DISP_H);
                    m.live_tx = tx;
                    m.live_ty = ty;
                    m.btn_q.push_back({tx, ty, ev.type == SDL_MOUSEBUTTONDOWN});
                }
                break;
            default:
                break;
        }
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
                        "[--selftest] IMAGE.hex DISKS\n");
        return 2;
    }
    const char *image_path = argv[argi];
    const char *disks_spec = argv[argi + 1];

    SdlMachine *m = new SdlMachine;
    m->raw_crt = raw_crt;
    if (selftest) m->echo_stdout = false;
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
    update_window_title(win, mhz, rom_only, raw_crt);

    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 2;
    }
    SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);

    SDL_Texture *tex = SDL_CreateTexture(
        ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, DISP_W, DISP_H);
    if (!tex) {
        fprintf(stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError());
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 2;
    }
    SDL_ShowCursor(SDL_DISABLE);
    SDL_UpdateTexture(tex, nullptr, m->shown_fb.data(), DISP_W * (int)sizeof(uint32_t));
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, nullptr, nullptr);
    SDL_RenderPresent(ren);

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    if (!selftest) setup_tty();

    m->reset();
#ifdef TOP_ULA
    if (!selftest) m->top.rootp->soc_ula__DOT__boot_log = 1;
#endif

    if (selftest) {
        // Boot to desktop, wait for two scanned-out vsync frames, exercise
        // SDL mouse + SDL PS/2 keyboard events through SDL_PollEvent, and
        // halt cleanly.
        int phase = 0;
        int ctrl_q_sent = 0;
        std::vector<uint32_t> snap;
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
        while (!g_quit && !m->top.halted && m->cycles < max_self_cycles) {
            for (int i = 0; i < 4000 * CLK_DIV && !m->top.halted; i++) {
                m->step();
                if (phase == 1 && m->vsync_rose &&
                    m->frames_scanned >= phase_frames + 3 &&
                    m->cycles - phase_at >= settle_min &&
                    (m->quiescent_frame_seen || m->cycles - phase_at >= 30000000ull * CLK_DIV))
                    break;
            }
            handle_sdl_events(*m, win, mhz, rom_only);
            if (m->frame_ready) {
                m->frame_ready = false;
                const uint32_t *src = m->raw_crt ? m->crt_fb.data() : m->shown_fb.data();
                SDL_UpdateTexture(tex, nullptr, src, DISP_W * (int)sizeof(uint32_t));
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
                       m->frames_scanned >= phase_frames + 3 &&
                       m->cycles - phase_at >= settle_min &&
                       (m->quiescent_frame_seen || m->cycles - phase_at >= 30000000ull * CLK_DIV)) {
                m->latch_coherent();
                for (int y = 0; y < DISP_H; y++) {
                    for (int x = 0; x < DISP_W; x++) {
                        uint32_t got_crt = m->crt_fb[(size_t)y * DISP_W + x];
                        uint32_t got_coh = m->shown_fb[(size_t)y * DISP_W + x];
                        int got = (got_crt == 0xFF000000u) ? 1 : 0;
                        if (y < 20 && got) bar_ink++;
                        size_t cidx = (size_t)DISP_BASE + (size_t)y * (DISP_W / W) + (size_t)(x / W);
                        uint64_t cell = (uint64_t)m->top.rootp->SOC_SYM(mem__DOT__m)[cidx & (CELLS - 1)];
                        int want = (int)((cell >> (x % W)) & 1u);
                        if (got != want || got_crt != got_coh) mismatch++;
                    }
                }
                mismatch += (long)m->scan_mismatches;
                snap = m->crt_fb;
                // Open the menu bar at (20, 8) via synthetic SDL mouse events.
                push_mouse_click(20, 8, scale);
                phase = 2;
                phase_at = m->cycles;
                phase_frames = m->frames_scanned;
            } else if (phase == 2 && m->cycles - phase_at >= click_wait &&
                       m->frames_scanned >= phase_frames + 3) {
                for (size_t i = 0; i < m->crt_fb.size(); i++)
                    if (m->crt_fb[i] != snap[i]) moved_px++;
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
                for (const char *p = cmd; *p; p++) m->uart_rx.push_back((uint8_t)*p);
                phase = 5;
            }
        }
#ifdef TOP_ULA
        if (m->top.halted) {
            for (int i = 0; i < 8000 * CLK_DIV; i++) m->step();
        }
#endif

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

    // 256-cycle fine-grained governor (matching baremetal/hexaforth.S -DIPS),
    // polling events and presenting frames at most 60 times a second.
    const uint64_t perf_hz = SDL_GetPerformanceFrequency();
    const uint64_t gov_cycles = 256ull * CLK_DIV;
    const double gov_ticks_f = (mhz > 0.0)
        ? (256.0 * (double)perf_hz / (mhz * 1000000.0))
        : 0.0;
    double next_tick_f = (double)SDL_GetPerformanceCounter();
    uint64_t last_poll_tick = SDL_GetPerformanceCounter();
    uint64_t last_present_tick = last_poll_tick;
    const uint64_t poll_interval = perf_hz / 500;       // 2 ms input poll
    const uint64_t present_interval = perf_hz / 60;     // 60 Hz display upload cap

    while (!g_quit && !m->top.halted) {
        for (uint64_t i = 0; i < gov_cycles && !m->top.halted; i++)
            m->step();

        if (mhz > 0.0) {
            next_tick_f += gov_ticks_f;
            uint64_t target = (uint64_t)next_tick_f;
            uint64_t now = SDL_GetPerformanceCounter();
            if (now < target) {
                while (true) {
                    now = SDL_GetPerformanceCounter();
                    if (now >= target) break;
                    uint64_t rem_us = (target - now) * 1000000ull / perf_hz;
                    if (rem_us > 500) usleep(200);
                }
            } else if (now - target > perf_hz / 50) {
                next_tick_f = (double)now;
            }
        }

        uint64_t now = SDL_GetPerformanceCounter();
        if (now - last_poll_tick >= poll_interval) {
            last_poll_tick = now;
            handle_sdl_events(*m, win, mhz, rom_only);
            poll_stdin(*m);
        }

        if (m->frame_ready && (now - last_present_tick >= present_interval)) {
            m->frame_ready = false;
            last_present_tick = now;
            const uint32_t *src = m->raw_crt ? m->crt_fb.data() : m->shown_fb.data();
            SDL_UpdateTexture(tex, nullptr, src, DISP_W * (int)sizeof(uint32_t));
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, nullptr, nullptr);
            SDL_RenderPresent(ren);
        }
    }

    restore_tty();
    bool saved = m->save_disk0();
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return saved ? 0 : 2;
}
