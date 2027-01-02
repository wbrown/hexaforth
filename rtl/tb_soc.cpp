// tb_soc.cpp - exercise the synthesisable machine (soc.v: CPU, hf_mem,
// clock, hf_video scanout, and the 16-bit parcel ring with terminal, disk,
// PS/2 keyboard and quadrature mouse stations).
//
//   tb_soc                              stdin is the UART; stdout is output
//   tb_soc clock TYPED.fs               compare port 0xe2 readings with cycles
//   tb_soc video TYPED.fs DISKS VM.mem  run TYPED.fs, capture one full frame
//                                       from hsync/vsync/vde/vid_px, and
//                                       compare every pixel with VM.mem
//   tb_soc ipl IPL.bin                  boot a bare ROM diskless over UART IPL
//   tb_soc desktop DISKS                boot a bare ROM from DISKS over the
//                                       ring, drive the quadrature mouse and
//                                       PS/2 keyboard, verify disk writeback
//                                       and verify scanned-out CRT frames
//   tb_soc bench DISKS [MEMORY.out]     run stdin with benchmark marks (31)
//                                       and disks on the ring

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
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#ifndef DISP_W
#define DISP_W (W == 16 ? 512 : 768)
#endif
#ifndef DISP_H
#define DISP_H (W == 16 ? 342 : 576)
#endif
#ifndef DISP_BASE
#define DISP_BASE (W == 64 ? 0x4000 : 0x8000)
#endif

#define MARK_CLK   30       // rtl/clock.fs marker before a 16-bit millisecond reading
#define MARK_BENCH 30       // bench/*.fs timing marker
#ifdef TOP_ULA
#define AFTER      1050     // 2-bit ring + Forth peripheral UART station + 8N1 shift
#else
#define AFTER      16       // maximum cycles from a reading to MARK_CLK arriving
#endif
#define ENOUGH     256      // minimum milliseconds rtl/clock.fs must span
#define DISK_BLOCK 1024

struct BenchMark {
    uint64_t cycles, executed, stolen;
};

struct Harness {
    TopSoc top;
    uint64_t cycles = 0;
    uint64_t executed = 0;
    uint64_t stolen = 0;

    std::vector<uint8_t> rx_in;
    size_t rx_at = 0;
    std::string console;
    bool echo_stdout = false;
    bool bench_marks = false;
    std::vector<BenchMark> marks;

    std::vector<std::vector<uint8_t>> disks;
    std::vector<std::string> disk_paths;
    std::vector<bool> disk_dirty;
    uint32_t cached_disk_key = 0xFFFFFFFFu;
    uint16_t cached_disk_blocks = 0;
    uint16_t cached_disk_rdata = 0;

    int qx_phase = 0, qy_phase = 0;
    int hw_x = 0, hw_y = 0;

    Harness() {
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

    bool load_disks(const char *spec) {
        if (!spec || !spec[0] || !strcmp(spec, "-")) return true;
        for (std::string rest = spec; !rest.empty();) {
            size_t comma = rest.find(',');
            std::string path = rest.substr(0, comma);
            rest = (comma == std::string::npos) ? "" : rest.substr(comma + 1);
            FILE *f = fopen(path.c_str(), "rb");
            if (!f) { perror(path.c_str()); return false; }
            fseek(f, 0, SEEK_END);
            std::vector<uint8_t> img(ftell(f));
            rewind(f);
            if (!img.empty() && fread(img.data(), 1, img.size(), f) != img.size()) {
                perror(path.c_str());
                fclose(f);
                return false;
            }
            fclose(f);
            disks.push_back(img);
            disk_paths.push_back(path);
            disk_dirty.push_back(false);
        }
        cached_disk_key = 0xFFFFFFFFu;
        return true;
    }

    bool save_disks() {
        for (size_t i = 0; i < disks.size(); i++) {
            if (!disk_dirty[i]) continue;
            FILE *f = fopen(disk_paths[i].c_str(), "wb");
            if (!f) { perror(disk_paths[i].c_str()); return false; }
            fwrite(disks[i].data(), 1, disks[i].size(), f);
            fclose(f);
        }
        return true;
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
        top.disk_rvalid = 1;
    }

    void reset() {
        top.rst = 1;
        for (int i = 0; i < CLK_DIV + 1; i++) {
            top.clk = 0;  top.eval();
            top.clk = 1;  top.eval();
        }
        top.rst = 0;
        cycles = 0;
        executed = 0;
        stolen = 0;
        qx_phase = 0;  qy_phase = 0;
        hw_x = 0;      hw_y = 0;
    }

    void step() {
        top.tx_ready = 1;
        top.rx_valid = rx_at < rx_in.size();
        top.rx_data  = rx_at < rx_in.size() ? rx_in[rx_at] : 0;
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
            if (drv < disks.size() && blk < 1024) {
                if (disks[drv].size() < (blk + 1) * DISK_BLOCK)
                    disks[drv].resize((blk + 1) * DISK_BLOCK, 0);
                disks[drv][off]     = (uint8_t)(top.disk_wdata & 0xff);
                disks[drv][off + 1] = (uint8_t)((top.disk_wdata >> 8) & 0xff);
                disk_dirty[drv] = true;
                cached_disk_key = 0xFFFFFFFFu;
            }
        }

        if (top.tx_valid) {
            if (bench_marks && top.tx_data == MARK_BENCH) {
                marks.push_back({cycles / CLK_DIV, executed, stolen});
            } else {
                console.push_back((char)top.tx_data);
                if (echo_stdout) putchar(top.tx_data);
            }
        }
        if (top.rx_ready) rx_at++;
        executed += top.rootp->SOC_SYM(cpu_exec);
        stolen   += top.rootp->SOC_SYM(rbusy);

        top.clk = 1;
        top.eval();
        cycles++;
    }

    void ticks(uint64_t n) {
        for (uint64_t i = 0; i < n; i++) step();
    }

    bool wait_for(const char *needle, uint64_t max_cycles) {
        size_t from = 0;
        size_t prev_len = console.size();
        size_t nlen = strlen(needle);
        if (console.find(needle, 0) != std::string::npos) return true;
        if (prev_len > nlen) from = prev_len - nlen;
        for (uint64_t i = 0; i < max_cycles && !top.halted; i++) {
            step();
            if (console.size() != prev_len) {
                prev_len = console.size();
                if (console.find(needle, from) != std::string::npos) return true;
                if (prev_len > nlen) from = prev_len - nlen;
            }
        }
        return console.find(needle) != std::string::npos;
    }

    // capture_frame reconstructs one full video frame exclusively from the
    // external hsync, vsync, csync_n, vde and vid_px pins.  Progressive mode
    // scans one field with hsync low on every vsync rising edge.  RS-170 525i
    // mode scans two half-line interlaced fields of 238,875 dots (262.5 by 910
    // dots per field and 525 hsyncs per frame) with hsync low before even
    // field 0 and hsync high before odd field 1.
    bool capture_frame(std::vector<uint8_t> &frame, long &dots, int &hsyncs, int &rows, int &bad_cols) {
        frame.assign((size_t)DISP_W * DISP_H, 0);
        dots = 0;  hsyncs = 0;  rows = 0;  bad_cols = 0;
        const uint64_t limit = 2000000;

        int prev_vs = top.vsync;
        uint64_t guard = 0;
        while (guard < limit) {
            step();
            guard++;
            if (!prev_vs && top.vsync && !top.hsync) break;
            prev_vs = top.vsync;
        }
        if (guard >= limit) return false;

        std::vector<std::vector<uint8_t>> f0_rows, f1_rows;
        std::vector<uint8_t> cur_row((size_t)DISP_W, 0);
        long f0_dots = 0;
        long bad_csync = 0;
        bool interlaced = false;
        int field = 0;

        prev_vs = top.vsync;
        int prev_hs = top.hsync;
        bool in_row = false;
        int col = 0;
        guard = 0;
        while (guard < limit) {
            step();
            guard++;
            dots++;
            if (!prev_hs && top.hsync) hsyncs++;
            prev_hs = top.hsync;
#ifdef TOP_ULA
            if ((int)top.csync_n != (int)(!(top.hsync ^ top.vsync))) bad_csync++;
#endif

            if (top.vde) {
                if (!in_row) {
                    in_row = true;
                    col = 0;
                    std::fill(cur_row.begin(), cur_row.end(), 0);
                }
                if (col < DISP_W) cur_row[(size_t)col] = top.vid_px ? 1 : 0;
                col++;
            } else if (in_row) {
                in_row = false;
                if (col != DISP_W) bad_cols++;
                if (field == 0) f0_rows.push_back(cur_row);
                else            f1_rows.push_back(cur_row);
            }

            if (!prev_vs && top.vsync) {
                if (field == 0 && top.hsync) {
                    interlaced = true;
                    f0_dots = dots;
                    field = 1;
                } else {
                    break;
                }
            }
            prev_vs = top.vsync;
        }
        if (guard >= limit || bad_cols != 0 || bad_csync != 0) return false;

        if (!interlaced) {
            rows = (int)f0_rows.size();
            if (rows != DISP_H) return false;
            for (int y = 0; y < DISP_H; y++)
                memcpy(&frame[(size_t)y * DISP_W], f0_rows[(size_t)y].data(), (size_t)DISP_W);
            return true;
        }

        rows = (int)(f0_rows.size() + f1_rows.size());
        long f1_dots = dots - f0_dots;
        if ((int)f0_rows.size() != DISP_H / 2 || (int)f1_rows.size() != DISP_H / 2)
            return false;
        if (f0_dots != 238875 || f1_dots != 238875 || hsyncs != 525)
            return false;
        for (int r = 0; r < DISP_H / 2; r++) {
            memcpy(&frame[(size_t)(2 * r) * DISP_W],     f0_rows[(size_t)r].data(), (size_t)DISP_W);
            memcpy(&frame[(size_t)(2 * r + 1) * DISP_W], f1_rows[(size_t)r].data(), (size_t)DISP_W);
        }
        return rows == DISP_H;
    }

    // Reads pixel (x, y) from soc.v's internal memory array, for checking
    // scanout alignment during interactive desktop tests.
    uint8_t mem_pixel(int x, int y) const {
        size_t cell_idx = (size_t)DISP_BASE + (size_t)y * (DISP_W / W) + (size_t)(x / W);
        int bit = x % W;
        uint64_t cell = top.rootp->SOC_SYM(mem__DOT__m)[cell_idx & ((1ull << AB) - 1)];
        return (cell >> bit) & 1;
    }

    void dump_memory(const char *path) const {
        FILE *f = fopen(path, "wb");
        if (!f) { perror(path); exit(2); }
        size_t ncells = 1ull << AB;
        for (size_t i = 0; i < ncells; i++) {
            uint64_t v = top.rootp->SOC_SYM(mem__DOT__m)[i];
            fwrite(&v, 1, W / 8, f);
        }
        fclose(f);
    }

    // Drives one 11-bit PS/2 frame (start=0, 8 data bits LSB first, odd
    // parity, stop=1) onto ps2_clk and ps2_data.
    void ps2_send(uint8_t b) {
        int par = 1;
        for (int i = 0; i < 8; i++) par ^= (b >> i) & 1;
        int bits[11];
        bits[0] = 0;
        for (int i = 0; i < 8; i++) bits[1 + i] = (b >> i) & 1;
        bits[9] = par;
        bits[10] = 1;
        for (int i = 0; i < 11; i++) {
            top.ps2_data = bits[i];
            ticks(16 * CLK_DIV);
            top.ps2_clk = 0;
            ticks(16 * CLK_DIV);
            top.ps2_clk = 1;
            ticks(16 * CLK_DIV);
        }
        top.ps2_data = 1;
        ticks(48 * CLK_DIV);
    }

    void ps2_key(uint8_t sc, bool shift = false, bool ext = false) {
        if (shift) ps2_send(0x12);
        if (ext)   ps2_send(0xe0);
        ps2_send(sc);
        if (ext)   ps2_send(0xe0);
        ps2_send(0xf0);
        ps2_send(sc);
        if (shift) { ps2_send(0xf0); ps2_send(0x12); }
#ifdef TOP_ULA
        ticks(40000 * CLK_DIV);
#endif
    }

    void ps2_ctrl_q() {
        ps2_send(0x14);
        ps2_send(0x15);
        ps2_send(0xf0);
        ps2_send(0x15);
        ps2_send(0xf0);
        ps2_send(0x14);
    }

    void ps2_type(const char *s) {
        for (; *s; s++) {
            uint8_t sc = 0;
            bool sh = false;
            switch (*s) {
                case 'a': case 'A': sc = 0x1c; sh = (*s == 'A'); break;
                case 'b': case 'B': sc = 0x32; sh = (*s == 'B'); break;
                case 'c': case 'C': sc = 0x21; sh = (*s == 'C'); break;
                case 'd': case 'D': sc = 0x23; sh = (*s == 'D'); break;
                case 'e': case 'E': sc = 0x24; sh = (*s == 'E'); break;
                case 'f': case 'F': sc = 0x2b; sh = (*s == 'F'); break;
                case 'g': case 'G': sc = 0x34; sh = (*s == 'G'); break;
                case 'h': case 'H': sc = 0x33; sh = (*s == 'H'); break;
                case 'i': case 'I': sc = 0x43; sh = (*s == 'I'); break;
                case 'j': case 'J': sc = 0x3b; sh = (*s == 'J'); break;
                case 'k': case 'K': sc = 0x42; sh = (*s == 'K'); break;
                case 'l': case 'L': sc = 0x4b; sh = (*s == 'L'); break;
                case 'm': case 'M': sc = 0x3a; sh = (*s == 'M'); break;
                case 'n': case 'N': sc = 0x31; sh = (*s == 'N'); break;
                case 'o': case 'O': sc = 0x44; sh = (*s == 'O'); break;
                case 'p': case 'P': sc = 0x4d; sh = (*s == 'P'); break;
                case 'q': case 'Q': sc = 0x15; sh = (*s == 'Q'); break;
                case 'r': case 'R': sc = 0x2d; sh = (*s == 'R'); break;
                case 's': case 'S': sc = 0x1b; sh = (*s == 'S'); break;
                case 't': case 'T': sc = 0x2c; sh = (*s == 'T'); break;
                case 'u': case 'U': sc = 0x3c; sh = (*s == 'U'); break;
                case 'v': case 'V': sc = 0x2a; sh = (*s == 'V'); break;
                case 'w': case 'W': sc = 0x1d; sh = (*s == 'W'); break;
                case 'x': case 'X': sc = 0x22; sh = (*s == 'X'); break;
                case 'y': case 'Y': sc = 0x35; sh = (*s == 'Y'); break;
                case 'z': case 'Z': sc = 0x1a; sh = (*s == 'Z'); break;
                case '1': sc = 0x16; break;  case '!': sc = 0x16; sh = true; break;
                case '2': sc = 0x1e; break;  case '@': sc = 0x1e; sh = true; break;
                case '3': sc = 0x26; break;  case '#': sc = 0x26; sh = true; break;
                case '4': sc = 0x25; break;  case '$': sc = 0x25; sh = true; break;
                case '5': sc = 0x2e; break;
                case '6': sc = 0x36; break;
                case '7': sc = 0x3d; break;
                case '8': sc = 0x3e; break;  case '*': sc = 0x3e; sh = true; break;
                case '9': sc = 0x46; break;
                case '0': sc = 0x45; break;
                case '-': sc = 0x4e; break;
                case '=': sc = 0x55; break;  case '+': sc = 0x55; sh = true; break;
                case '.': sc = 0x49; break;
                case ' ': sc = 0x29; break;
                case '\n': case '\r': sc = 0x5a; break;
                default: break;
            }
            if (sc) ps2_key(sc, sh);
        }
    }

    // Steps the 5-wire quadrature mouse pins to screen pixel (px, py).
    void mouse_to(int px, int py) {
        static const int GRAY[4] = {0, 1, 3, 2};
#ifdef TOP_ULA
        const int step = 64;
#else
        const int step = 16;
#endif
        int tx = ((px * 32768 + DISP_W - 1) / DISP_W + (step - 1)) & ~(step - 1);
        int ty = ((py * 32768 + DISP_H - 1) / DISP_H + (step - 1)) & ~(step - 1);
        if (tx > 32768 - step) tx = 32768 - step;
        if (ty > 32768 - step) ty = 32768 - step;
        if (tx < 0) tx = 0;
        if (ty < 0) ty = 0;

        while (hw_x != tx || hw_y != ty) {
            if (hw_x != tx) {
                int dir = (tx > hw_x) ? 1 : -1;
                qx_phase = (qx_phase + dir) & 3;
                hw_x += dir * step;
                top.mx_a = (GRAY[qx_phase] >> 1) & 1;
                top.mx_b = GRAY[qx_phase] & 1;
            }
            if (hw_y != ty) {
                int dir = (ty > hw_y) ? 1 : -1;
                qy_phase = (qy_phase + dir) & 3;
                hw_y += dir * step;
                top.my_a = (GRAY[qy_phase] >> 1) & 1;
                top.my_b = GRAY[qy_phase] & 1;
            }
#ifdef TOP_ULA
            ticks(1200 * CLK_DIV);
#else
            ticks(6 * CLK_DIV);
#endif
        }
#ifdef TOP_ULA
        ticks(14000 * CLK_DIV);
#else
        ticks(256 * CLK_DIV);
#endif
    }

    void mouse_button(bool down) {
        top.m_btn = down ? 1 : 0;
#ifdef TOP_ULA
        ticks(5000 * CLK_DIV);
#else
        ticks(256 * CLK_DIV);
#endif
    }
};

static bool slurp(FILE *f, std::vector<uint8_t> &out) {
    for (int c; (c = getc(f)) != EOF;) out.push_back((uint8_t)c);
    return true;
}

static int run_clock(const char *path) {
    FILE *from = fopen(path, "rb");
    if (!from) { perror(path); return 2; }
    Harness *h = new Harness;
    slurp(from, h->rx_in);
    fclose(from);

    uint64_t marked = 0;
    int taking = 0;
    unsigned reading = 0, last = 0;
    long readings = 0, wrong = 0;

    h->reset();
    while (!h->top.halted && h->cycles < 2000000000ull) {
        size_t before = h->console.size();
        h->step();
        if (h->console.size() > before) {
            uint8_t b = (uint8_t)h->console.back();
            h->console.pop_back();
            if (taking == 2) { reading = b; taking--; }
            else if (taking == 1) {
                reading |= (unsigned)b << 8;
                taking--;
                uint64_t sys_marked = marked / CLK_DIV;
                unsigned least = ((sys_marked >= AFTER ? sys_marked - AFTER : 0) / MSEC) & 0xffff;
                unsigned most  = (sys_marked / MSEC) & 0xffff;
                readings++;
                last = reading;
                if (reading != least && reading != most && ++wrong <= 20)
                    printf("FAIL at cycle %llu the clock read %u, and %u milliseconds had passed\n",
                           (unsigned long long)marked, reading, most);
            } else if (b == MARK_CLK) {
                marked = h->cycles - 1;
                taking = 2;
            } else {
                putchar(b);
            }
        }
    }
    printf("\n%ld readings of the clock, the last %u, and %ld wrong\n", readings, last, wrong);
    if (last < ENOUGH) printf("FAIL the readings are to pass %d milliseconds\n", ENOUGH);
    if (!h->top.halted) printf("FAIL the machine did not halt\n");
    return !h->top.halted || wrong || last < ENOUGH;
}

static int run_video(const char *typed_path, const char *disks_spec, const char *vm_mem_path) {
    FILE *from = fopen(typed_path, "rb");
    if (!from) { perror(typed_path); return 2; }
    Harness *h = new Harness;
    if (!h->load_disks(disks_spec)) return 2;
    slurp(from, h->rx_in);
    fclose(from);

    FILE *vf = fopen(vm_mem_path, "rb");
    if (!vf) { perror(vm_mem_path); return 2; }
    std::vector<uint8_t> vm_mem;
    slurp(vf, vm_mem);
    fclose(vf);

    h->reset();
    while (!h->top.halted && h->cycles < 50000000ull * CLK_DIV) h->step();
    if (!h->top.halted) {
        printf("FAIL the machine did not halt while running %s\n", typed_path);
        return 1;
    }

    std::vector<uint8_t> frame;
    long dots = 0;
    int hsyncs = 0, rows = 0, bad_cols = 0;
    if (!h->capture_frame(frame, dots, hsyncs, rows, bad_cols)) {
        printf("FAIL video scanout produced %d rows (want %d) with %d bad line widths\n",
               rows, DISP_H, bad_cols);
        return 1;
    }

    long differ = 0, ink = 0;
    for (int y = 0; y < DISP_H; y++) {
        for (int x = 0; x < DISP_W; x++) {
            size_t cell_idx = (size_t)DISP_BASE + (size_t)y * (DISP_W / W) + (size_t)(x / W);
            int bit = x % W;
            size_t byte_off = cell_idx * (W / 8) + (size_t)(bit / 8);
            uint8_t want = (byte_off < vm_mem.size()) ? ((vm_mem[byte_off] >> (bit & 7)) & 1) : 0;
            uint8_t got  = frame[(size_t)y * DISP_W + x];
            if (got) ink++;
            if (got != want) differ++;
        }
    }
    printf("scanout %d by %d (%ld dot clocks, %d hsyncs, %ld ink pixels): %ld of %ld pixels differ from vm.c\n",
           DISP_W, DISP_H, dots, hsyncs, ink, differ, (long)DISP_W * DISP_H);
    if (ink == 0) {
        printf("FAIL the scanned-out screen is blank\n");
        return 1;
    }
    return differ != 0;
}

static int run_ipl(const char *ipl_path) {
    FILE *f = fopen(ipl_path, "rb");
    if (!f) { perror(ipl_path); return 2; }
    std::vector<uint8_t> payload;
    slurp(f, payload);
    fclose(f);

    Harness *h = new Harness;
    h->reset();
    if (!h->wait_for("no disk, ready to receive", 5000000ull * CLK_DIV)) {
        printf("FAIL bare ROM without a disk did not ask for IPL; console said:\n%s\n", h->console.c_str());
        return 1;
    }
    const char *check_cmd = "\n17 5 * .\nbye\n";
    h->rx_in.insert(h->rx_in.end(), payload.begin(), payload.end());
    h->rx_in.insert(h->rx_in.end(), check_cmd, check_cmd + strlen(check_cmd));

    while (!h->top.halted && h->cycles < 300000000ull * CLK_DIV) h->step();
#ifdef TOP_ULA
    if (h->top.halted) h->ticks(8000 * CLK_DIV);
#endif
    bool ok = h->top.halted && h->console.find("85  ok") != std::string::npos;
    printf("%s diskless bare ROM loaded %zu IPL bytes over ring terminal and computed 85\n",
           ok ? "ok  " : "FAIL", payload.size());
    if (!ok) printf("console said:\n%s\n", h->console.c_str());
    return !ok;
}

static double mono_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int run_desktop(const char *disks_spec, bool boot_log = false) {
    Harness *h = new Harness;
    if (!h->load_disks(disks_spec) || h->disks.empty()) return 2;
    if (boot_log) h->echo_stdout = true;
    double t_start = mono_sec();
    h->reset();
#ifdef TOP_ULA
    if (boot_log) h->top.rootp->soc_ula__DOT__boot_log = 1;
#endif

    if (!h->wait_for("desktop\r\n", 250000000ull * CLK_DIV) || h->console.find("error") != std::string::npos) {
        printf("FAIL bare ROM did not reach desktop over the ring disk; console said:\n%s\n",
               h->console.c_str());
        return 1;
    }
    double t_boot = mono_sec() - t_start;
    uint64_t boot_sys_clk = h->cycles / CLK_DIV;
    uint64_t boot_insns   = h->executed;
    h->ticks(500000ull * CLK_DIV);

    // Capture Frame 1 off hsync/vsync/vde/vid_px and verify exact match with
    // display memory and non-empty menu bar.
    std::vector<uint8_t> frame1, frame2;
    long dots = 0, bar_ink = 0, mismatch1 = 0;
    int hsyncs = 0, rows = 0, bad_cols = 0;
    if (!h->capture_frame(frame1, dots, hsyncs, rows, bad_cols)) {
        printf("FAIL desktop frame 1 scanout failed (%d rows, %d bad widths)\n", rows, bad_cols);
        return 1;
    }
    for (int y = 0; y < DISP_H; y++) {
        for (int x = 0; x < DISP_W; x++) {
            uint8_t got = frame1[(size_t)y * DISP_W + x];
            if (y < 20 && got) bar_ink++;
            if (got != h->mem_pixel(x, y)) mismatch1++;
        }
    }
    if (mismatch1 != 0 || bar_ink == 0) {
        printf("FAIL desktop frame 1: %ld scanout mismatches, %ld menu bar ink pixels\n",
               mismatch1, bar_ink);
        return 1;
    }

    // Open the Windows menu with the 5-wire quadrature mouse at (20, 8) and
    // pick "Forth" at (30, 108) so the background task compiles forth/term.fs
    // from the ring disk and opens its window.
    size_t log_before = h->console.size();
    h->mouse_to(20, 8);
    h->mouse_button(true);
    h->mouse_button(false);
    h->ticks(150000ull * CLK_DIV);
    h->mouse_to(30, 108);
    double t_app0 = mono_sec();
    uint64_t app_clk0 = h->cycles / CLK_DIV;
    uint64_t app_ins0 = h->executed;
    h->mouse_button(true);
    h->mouse_button(false);

    // Wait for term.fs ("Forth", 12 blocks + text.fs 19 + winplace.fs 2)
    // compilation and window draw to settle.
    if (!h->wait_for("winplace.fs", 120000000ull * CLK_DIV)) {
        printf("FAIL picking Forth from the menu did not compile term.fs; console said:\n%s\n",
               h->console.c_str());
        return 1;
    }
    if (boot_log) {
        size_t wp_pos = h->console.rfind("winplace.fs");
        for (uint64_t i = 0; i < 30000000ull * CLK_DIV && !h->top.halted; i++) {
            if (h->console.find("...........", wp_pos) != std::string::npos) break;
            h->step();
        }
        double t_app = mono_sec() - t_app0;
        uint64_t app_sys_clk = (h->cycles / CLK_DIV) - app_clk0;
        uint64_t app_insns   = h->executed - app_ins0;
        const double hz = 15667200.0 / (double)CLK_DIV;
        printf("\n[ula-time] cold boot to desktop (58 bin + 25 src blocks): %llu sys_clk (%.2f s @ %.2f MHz), %llu insns\n",
               (unsigned long long)boot_sys_clk, (double)boot_sys_clk / hz, hz / 1e6,
               (unsigned long long)boot_insns);
        printf("[ula-time] Forth menu app compile (33 src blocks: term.fs, text.fs and winplace.fs): %llu sys_clk (%.2f s @ %.2f MHz), %llu insns\n",
               (unsigned long long)app_sys_clk, (double)app_sys_clk / hz, hz / 1e6,
               (unsigned long long)app_insns);
        fprintf(stderr, "[ula-host] boot %.2f s wall (%.1f%% realtime), Forth app %.2f s wall (%.1f%% realtime)\n",
                t_boot, ((double)boot_sys_clk / hz) * 100.0 / (t_boot > 1e-6 ? t_boot : 1e-6),
                t_app,  ((double)app_sys_clk  / hz) * 100.0 / (t_app  > 1e-6 ? t_app  : 1e-6));
        h->ticks(10000000ull * CLK_DIV);
    } else {
        h->ticks(30000000ull * CLK_DIV);
    }

    // Type Forth commands via real 11-bit PS/2 Set-2 waveforms on ps2_clk
    // and ps2_data: store two lopsided markers ($5a3c and 17*5 = 85) into
    // block 1 and flush it back to disk 0 over OP_WRITE on the ring.
    h->ps2_type("$5a3c 1 cblock ! 17 5 * 1 cblock 1+ ! update flush\n");
    h->ticks(8000000ull * CLK_DIV);

    // Drag the Forth window's title bar (+32, +24) with the quadrature mouse.
    std::vector<uint8_t> before_drag;
    h->capture_frame(before_drag, dots, hsyncs, rows, bad_cols);
    h->mouse_to(120, 36);
    h->mouse_button(true);
    h->ticks(150000ull * CLK_DIV);
    h->mouse_to(152, 60);
    h->mouse_button(false);
    h->ticks(2000000ull * CLK_DIV);

    long mismatch2 = 0, moved_px = 0;
    if (!h->capture_frame(frame2, dots, hsyncs, rows, bad_cols)) {
        printf("FAIL desktop frame 2 scanout failed\n");
        return 1;
    }
    for (int y = 0; y < DISP_H; y++) {
        for (int x = 0; x < DISP_W; x++) {
            uint8_t got = frame2[(size_t)y * DISP_W + x];
            if (got != h->mem_pixel(x, y)) mismatch2++;
            if (y >= 20 && got != before_drag[(size_t)y * DISP_W + x]) moved_px++;
        }
    }

    // Verify block 1 on disk 0 received both cells ($5a3c and 85 = $55)
    // via OP_WRITE over the ring.
    size_t c1 = 1 * DISK_BLOCK;
    uint16_t cell0 = 0, cell1 = 0;
    if (c1 + (W / 8) * 2 <= h->disks[0].size()) {
        cell0 = (uint16_t)(h->disks[0][c1] | (h->disks[0][c1 + 1] << 8));
        size_t off1 = c1 + (W / 8);
        cell1 = (uint16_t)(h->disks[0][off1] | (h->disks[0][off1 + 1] << 8));
    }

    // Close the Forth window with PS/2 Ctrl+Q, leave the desktop with a
    // second PS/2 Ctrl+Q, and halt from the prompt.
    h->ps2_ctrl_q();
    h->ticks(2000000ull * CLK_DIV);
    h->ps2_ctrl_q();
    h->ticks(1000000ull * CLK_DIV);
    const char *bye_cmd = "bye\n";
    h->rx_in.insert(h->rx_in.end(), bye_cmd, bye_cmd + strlen(bye_cmd));
    while (!h->top.halted && h->cycles < 500000000ull * CLK_DIV) h->step();
#ifdef TOP_ULA
    if (h->top.halted) h->ticks(8000 * CLK_DIV);
#endif

    bool disk_ok = (cell0 == 0x5a3c) && (cell1 == 85);
    bool drag_ok = (mismatch2 == 0) && (moved_px > 200);
    bool halt_ok = h->top.halted;
    printf("%s ROM cold-booted desktop (%d-bit, %dx%d): scanout exact (0 mismatches), "
           "mouse drag changed %ld px, PS/2 + ring disk wrote $%04x and %u, %s after %llu cycles\n",
           (disk_ok && drag_ok && halt_ok) ? "ok  " : "FAIL",
           W, DISP_W, DISP_H, moved_px, cell0, cell1,
           halt_ok ? "halted" : "did not halt", (unsigned long long)h->cycles);
    return !(disk_ok && drag_ok && halt_ok);
}

static int run_bench(const char *disks_spec, const char *mem_out) {
    Harness *h = new Harness;
    if (!h->load_disks(disks_spec)) return 2;
    slurp(stdin, h->rx_in);
    h->echo_stdout = true;
    h->bench_marks = true;
    h->reset();
    while (!h->top.halted && h->cycles < 2000000000ull * CLK_DIV) h->step();
#ifdef TOP_ULA
    if (h->top.halted) h->ticks(8000 * CLK_DIV);
#endif
    fprintf(stderr, "\n");
    for (size_t i = 1; i < h->marks.size(); i++) {
        const BenchMark &a = h->marks[i - 1], &b = h->marks[i];
        fprintf(stderr, "mark %zu to %zu: %llu cycles, %llu instructions (%llu memory cycles stolen)\n",
                i, i + 1,
                (unsigned long long)(b.cycles - a.cycles),
                (unsigned long long)(b.executed - a.executed),
                (unsigned long long)(b.stolen - a.stolen));
    }
    fprintf(stderr, "%s after %llu cycles, %llu instructions (%llu stolen)\n",
            h->top.halted ? "halted" : "stopped",
            (unsigned long long)(h->cycles / CLK_DIV),
            (unsigned long long)h->executed,
            (unsigned long long)h->stolen);
    if (mem_out) h->dump_memory(mem_out);
    if (!h->save_disks()) return 2;
    return h->top.halted ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "clock")) return run_clock(argv[2]);
    if (argc == 5 && !strcmp(argv[1], "video")) return run_video(argv[2], argv[3], argv[4]);
    if (argc == 3 && !strcmp(argv[1], "ipl")) return run_ipl(argv[2]);
    if (argc == 3 && !strcmp(argv[1], "desktop")) return run_desktop(argv[2], false);
    if (argc == 4 && !strcmp(argv[1], "--boot-log") && !strcmp(argv[2], "desktop"))
        return run_desktop(argv[3], true);
    if ((argc == 3 || argc == 4) && !strcmp(argv[1], "bench"))
        return run_bench(argv[2], argc == 4 ? argv[3] : nullptr);
    if (argc != 1) {
        fprintf(stderr, "usage: tb_soc | tb_soc clock FILE | tb_soc video FILE DISKS VM.mem | "
                        "tb_soc ipl IPL.bin | tb_soc desktop DISKS | tb_soc bench DISKS [MEM.out]\n");
        return 2;
    }

    Harness *h = new Harness;
    slurp(stdin, h->rx_in);
    h->echo_stdout = true;
    h->reset();
    while (!h->top.halted && h->cycles < 2000000000ull) h->step();
    fprintf(stderr, "\n%s after %llu cycles\n", h->top.halted ? "halted" : "stopped",
            (unsigned long long)h->cycles);
    return h->top.halted ? 0 : 1;
}
