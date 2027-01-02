// tb_periph_rom.cpp - Pin-level Verilator test bench for four daisy-chained
// 40-pin peripheral controller ULAs (rtl/ula_periph.v) running one identical
// universal 2KB Forth station ROM (forth/periph.fs) from 2716 EPROM + 2114A
// SRAM (ttl_periph_mem SMALL_MAP = 1).
//
// Exercises:
//   1. 2-bit ring enumeration (OP_ENUM) and OP_INFO across all 4 strap modes
//   2. Station 1 (strap 00): 8N1 RS-232 UART TX/RX + OP_CREDIT backpressure
//   3. Station 2 (strap 01): 19-wire Shugart SA850 8-inch floppy seek,
//      TRK00# recalibration, $A1FE/$A1FB MFM sector read and writeback
//   4. Station 3 (strap 10): PS/2 Set-2 make/break/$E0 keyboard + 5-wire
//      Gray-code quadrature mouse motion, settling and button pulses
//   5. Live RAM hot-patching over OP_POKE ($04) and OP_CALL ($05):
//      - patching Station 3's mouse step scale live without reset
//      - downloading a custom parallel-instrument GPIO personality onto
//        unstrapped Station 4 (strap 11) and invoking a new ring opcode ($50)

#ifdef TOP_STATION8
#include "Vula_station8_ring_board.h"
typedef Vula_station8_ring_board TopRingBoard;
static const int BOOT_TICKS = 60000;
static const int QUAD_TICKS = 1200;
static const int BTN_TICKS  = 14000;
static const int INIT_STEP  = 64;
#else
#include "Vula_periph_ring_board.h"
typedef Vula_periph_ring_board TopRingBoard;
static const int BOOT_TICKS = 20000;
static const int QUAD_TICKS = 6;
static const int BTN_TICKS  = 256;
static const int INIT_STEP  = 16;
#endif
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

struct RingFrame {
    std::vector<uint16_t> words;
};

struct ShugartSurface {
    static const int SECT_WORDS = 524;
    static const int HALF_CLK   = 9; // 18 clocks/bit = 288 clocks/word

    std::vector<uint8_t> disks[4];
    int  cyl[4]       = {5, 3, 0, 0}; // start off track 0 to test recalibrate
    bool wprot[4]     = {false, false, false, false};
    int  step_pulses  = 0;
    int  prev_step_n  = 1;

    int  div_cnt      = 0;
    int  rclk         = 1;
    int  rdata        = 1;
    int  r_bit        = 0;
    int  trk_sec      = 0;
    int  sec_wi       = 0;
    uint16_t cur_word = 0;

    int  id_cyl       = 0;
    int  id_side      = 0;
    int  id_sec       = 0;

    bool     w_active = false;
    bool     w_synced = false;
    uint16_t w_sr     = 0;
    int      w_bit    = 0;
    int      w_word   = 0;

    int selected(uint16_t ctrl) const {
        int ds_n = (ctrl >> 5) & 0xf;
        for (int d = 0; d < 4; d++)
            if (((ds_n >> d) & 1) == 0) return d;
        return -1;
    }

    uint16_t sector_word(int drv, int c, int side, int sec, int wi) {
        if (wi == 0) return 0x0000;
        if (wi == 1) {
            id_cyl = c; id_side = side; id_sec = sec;
            return 0xa1fe;
        }
        if (wi == 2) return (uint16_t)((c << 8) | (side << 7) | sec);
        if (wi >= 3 && wi <= 6) return 0x0000;
        if (wi == 7) return 0xa1fb;
        if (wi >= 8 && wi < 520) {
            size_t blk = ((size_t)c << 4) | ((size_t)side << 3) | (size_t)sec;
            size_t off = blk * 1024 + (size_t)(wi - 8) * 2;
            if (drv >= 0 && drv < 4 && off + 1 < disks[drv].size())
                return (uint16_t)(disks[drv][off] | (disks[drv][off + 1] << 8));
            return 0x0000;
        }
        return 0x0000;
    }

    void step(TopRingBoard &top) {
        uint16_t ctrl   = top.flp_ctrl;
        int wgate_n     = ctrl & 1;
        int step_n      = (ctrl >> 1) & 1;
        int dir_out     = (ctrl >> 2) & 1;
        int side        = ((ctrl >> 3) & 1) ? 0 : 1;
        int sel         = selected(ctrl);

        if (prev_step_n == 1 && step_n == 0 && sel >= 0) {
            step_pulses++;
            if (dir_out) { if (cyl[sel] > 0)  cyl[sel]--; }
            else         { if (cyl[sel] < 76) cyl[sel]++; }
        }
        prev_step_n = step_n;

        bool ready = (sel >= 0 && !disks[sel].empty());
        top.flp_ready_n = ready ? 0 : 1;
        top.flp_trk00_n = (sel >= 0 && cyl[sel] == 0) ? 0 : 1;
        top.flp_wprot_n = (sel >= 0 && wprot[sel]) ? 0 : 1;
        top.flp_index_n = (trk_sec == 0 && sec_wi == 0) ? 0 : 1;

        if (wgate_n == 1) {
            if (w_active) {
                w_active = false;
                w_synced = false;
                trk_sec  = (id_sec + 1) & 7;
                sec_wi   = 0;
                r_bit    = 0;
            }
        } else if (ready && !wprot[sel]) {
            w_active = true;
        }

        if (++div_cnt >= HALF_CLK) {
            div_cnt = 0;
            if (rclk == 0) {
                // Rising edge of RCLK: prepare RDATA for upcoming falling edge
                // and sample WDATA when WGATE# is low.
                rclk = 1;
                if (r_bit == 0) {
                    int c = (sel >= 0) ? cyl[sel] : 0;
                    cur_word = ready ? sector_word(sel, c, side, trk_sec, sec_wi) : 0;
                }
                rdata = (cur_word >> r_bit) & 1;

                if (w_active) {
                    int wb = top.flp_wdata & 1;
                    w_sr = (uint16_t)((w_sr >> 1) | (wb << 15));
                    if (!w_synced) {
                        if (w_sr == 0xa1fb) {
                            w_synced = true;
                            w_bit    = 0;
                            w_word   = 0;
                        }
                    } else if (++w_bit == 16) {
                        w_bit = 0;
                        if (w_word < 512 && sel >= 0) {
                            size_t blk = ((size_t)id_cyl << 4) |
                                         ((size_t)id_side << 3) | (size_t)id_sec;
                            size_t off = blk * 1024 + (size_t)w_word * 2;
                            if (off + 1 < disks[sel].size()) {
                                disks[sel][off]     = (uint8_t)(w_sr & 0xff);
                                disks[sel][off + 1] = (uint8_t)(w_sr >> 8);
                            }
                        }
                        if (++w_word >= 512) w_synced = false;
                    }
                }
            } else {
                // Falling edge of RCLK: ula_periph samples RDATA and shifts WDATA.
                rclk = 0;
                if (++r_bit == 16) {
                    r_bit = 0;
                    if (++sec_wi >= SECT_WORDS) {
                        sec_wi  = 0;
                        trk_sec = (trk_sec + 1) & 7;
                    }
                }
            }
        }

        top.flp_rclk  = rclk;
        top.flp_rdata = rdata;
    }
};

struct Harness {
    TopRingBoard top;
    ShugartSurface floppy;
    uint64_t cycles = 0;

    // Host 2-bit ring serializer / deserializer
    struct OutBeat { uint8_t d; uint8_t last; };
    std::deque<OutBeat> ring_tx_q;
    uint16_t ring_rx_sr = 0;
    int      ring_rx_cnt = 0;
    RingFrame cur_rx_frame;
    std::deque<RingFrame> rx_frames;

    // Station 1 8N1 UART bit-banger (baud_div = 0 -> 1 clock/bit)
    std::deque<uint8_t> uart_in;
    std::string         uart_out;
    int                 utx_state = 0;
    uint8_t             utx_shift = 0;
    int                 urx_state = 0;
    uint8_t             urx_cur   = 0;

    // Station 3 quadrature state
    int qx_phase = 0, qy_phase = 0;

    Harness() {
        top.clk = 0;
        top.rst = 1;
        top.rin_d = 0;
        top.rin_last = 0;
        top.rin_valid = 0;
        top.rout_ready = 1;
        top.uart_rxd = 1;
        top.flp_rclk = 1;
        top.flp_rdata = 1;
        top.flp_trk00_n = 1;
        top.flp_index_n = 1;
        top.flp_ready_n = 1;
        top.flp_wprot_n = 1;
        top.ps2_clk = 1;
        top.ps2_data = 1;
        top.mx_a = 0; top.mx_b = 0;
        top.my_a = 0; top.my_b = 0;
        top.m_btn = 0;
        top.ext_drv = 0;
        top.ext_drv_en = 0;
    }

    void tick() {
        if (!top.rst) {
            // Drive outgoing 2-bit ring beats
            if (!ring_tx_q.empty()) {
                top.rin_valid = 1;
                top.rin_d     = ring_tx_q.front().d;
                top.rin_last  = ring_tx_q.front().last;
            } else {
                top.rin_valid = 0;
                top.rin_d     = 0;
                top.rin_last  = 0;
            }

            // Drive 8N1 UART RXD onto Station 1 gpio[0]
            if (urx_state == 0) {
                if (!uart_in.empty() && top.uart_rts) {
                    urx_cur = uart_in.front();
                    uart_in.pop_front();
                    top.uart_rxd = 0;
                    urx_state = 1;
                } else {
                    top.uart_rxd = 1;
                }
            } else if (urx_state <= 8) {
                top.uart_rxd = (urx_cur >> (urx_state - 1)) & 1;
                urx_state++;
            } else if (urx_state == 9) {
                top.uart_rxd = 1;
                urx_state = 10;
            } else {
                top.uart_rxd = 1;
                urx_state = 0;
            }

            floppy.step(top);
        }

        top.clk = 0;
        top.eval();

        if (!top.rst) {
            if (top.rin_valid && top.rin_ready && !ring_tx_q.empty())
                ring_tx_q.pop_front();

            if (top.rout_valid && top.rout_ready) {
                ring_rx_sr = (uint16_t)((ring_rx_sr >> 2) | ((top.rout_d & 3) << 14));
                if (++ring_rx_cnt == 8) {
                    ring_rx_cnt = 0;
                    cur_rx_frame.words.push_back(ring_rx_sr);
                    if (top.rout_last) {
                        rx_frames.push_back(cur_rx_frame);
                        cur_rx_frame.words.clear();
                    }
                }
            }

            // Sample 8N1 UART TXD from Station 1 gpio[1]
            int txd = top.uart_txd & 1;
            if (utx_state == 0) {
                if (txd == 0) { utx_shift = 0; utx_state = 1; }
            } else if (utx_state <= 8) {
                utx_shift |= (uint8_t)(txd << (utx_state - 1));
                utx_state++;
            } else {
                if (txd == 1) uart_out.push_back((char)utx_shift);
                utx_state = 0;
            }
        }

        top.clk = 1;
        top.eval();
        if (!top.rst) cycles++;
    }

    void ticks(uint64_t n) {
        for (uint64_t i = 0; i < n; i++) tick();
    }

    void reset() {
        top.rst = 1;
        for (int i = 0; i < 8; i++) {
            top.clk = 0; top.eval();
            top.clk = 1; top.eval();
        }
        top.rst = 0;
        top.eval();
        cycles = 0;
    }

    void send_frame(const std::vector<uint16_t> &words) {
        for (size_t wi = 0; wi < words.size(); wi++) {
            uint16_t w = words[wi];
            bool is_last_word = (wi + 1 == words.size());
            for (int b = 0; b < 8; b++) {
                uint8_t d = (w >> (b * 2)) & 3;
                uint8_t l = (is_last_word && b == 7) ? 1 : 0;
                ring_tx_q.push_back({d, l});
            }
        }
    }

    bool wait_frame(RingFrame &out, uint64_t limit = 5000000ull) {
        for (uint64_t i = 0; i < limit; i++) {
            if (!rx_frames.empty()) {
                out = rx_frames.front();
                rx_frames.pop_front();
                return true;
            }
            tick();
        }
        return false;
    }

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
            ticks(16);
            top.ps2_clk = 0;
            ticks(16);
            top.ps2_clk = 1;
            ticks(16);
        }
        top.ps2_data = 1;
        ticks(48);
    }

    void quad_steps(int dx, int dy) {
        static const int GRAY[4] = {0, 1, 3, 2};
        while (dx != 0 || dy != 0) {
            if (dx != 0) {
                int s = (dx > 0) ? 1 : -1;
                qx_phase = (qx_phase + s) & 3;
                dx -= s;
                top.mx_a = (GRAY[qx_phase] >> 1) & 1;
                top.mx_b = GRAY[qx_phase] & 1;
            }
            if (dy != 0) {
                int s = (dy > 0) ? 1 : -1;
                qy_phase = (qy_phase + s) & 3;
                dy -= s;
                top.my_a = (GRAY[qy_phase] >> 1) & 1;
                top.my_b = GRAY[qy_phase] & 1;
            }
            ticks(QUAD_TICKS);
        }
    }
};

static std::map<std::string, uint16_t> load_lst(const char *path) {
    std::map<std::string, uint16_t> syms;
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); exit(2); }
    char line[128];
    while (fgets(line, sizeof line, f)) {
        unsigned addr = 0;
        char name[96] = {0};
        if (sscanf(line, "%x %95s", &addr, name) == 2)
            syms[name] = (uint16_t)addr;
    }
    fclose(f);
    return syms;
}

static uint16_t sym_of(const std::map<std::string, uint16_t> &syms, const char *name) {
    std::map<std::string, uint16_t>::const_iterator it = syms.find(name);
    if (it == syms.end()) {
        fprintf(stderr, "missing ROM symbol in periph.lst: %s\n", name);
        exit(2);
    }
    return it->second;
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    if (argc != 2) {
        fprintf(stderr, "usage: tb_periph_rom PERIPH.lst\n");
        return 2;
    }
    std::map<std::string, uint16_t> syms = load_lst(argv[1]);

    Harness *h = new Harness;
    // Populate Drive 0 with 64KB (64 blocks of 1KB); leave Drive 1 empty.
    h->floppy.disks[0].assign(64 * 1024, 0);
    // Pre-fill block 0x002B (cyl 2, side 1, sec 3) with lopsided binary data
    // INCLUDING $A1FE and $A1FB address-mark values inside the payload!
    const uint16_t rd_blk = 0x002b;
    for (int w = 0; w < 512; w++) {
        uint16_t val = (w == 7)   ? 0xa1fe :
                       (w == 19)  ? 0xa1fb :
                       (w == 255) ? 0xffff :
                       (w == 256) ? 0x0000 :
                       (uint16_t)((w * 0x0137u) ^ 0x5a3cu);
        h->floppy.disks[0][rd_blk * 1024 + w * 2]     = (uint8_t)(val & 0xff);
        h->floppy.disks[0][rd_blk * 1024 + w * 2 + 1] = (uint8_t)(val >> 8);
    }

    h->reset();
    // Let all 4 stations run init-vars + init-strap.
    h->ticks(BOOT_TICKS);

    // 1. Ring enumeration (OP_ENUM) and OP_INFO across all 4 strapped ULAs
    RingFrame fr;
    h->send_frame({0xf001, 0x0001});
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0xf001 || fr.words[1] != 5) {
        printf("FAIL OP_ENUM returned wrong station count\n");
        return 1;
    }

    for (uint16_t id = 1; id <= 4; id++) {
        h->send_frame({(uint16_t)((id << 12) | 0x0002)});
        if (!h->wait_frame(fr) || fr.words.size() != 2 ||
            fr.words[0] != (uint16_t)((id << 8) | 0x0002) ||
            fr.words[1] != id) {
            printf("FAIL station %u OP_INFO returned %04x %04x\n",
                   id, fr.words.empty() ? 0 : fr.words[0],
                   fr.words.size() < 2 ? 0 : fr.words[1]);
            return 1;
        }
    }

    // 2. Station 1 (strap 00): 8N1 RS-232 UART TX/RX and 2-credit flow control
    const char *msg = "Hi!";
    for (int i = 0; msg[i]; i++)
        h->send_frame({0x1010, (uint16_t)(uint8_t)msg[i]});
    h->ticks(30000);
    if (h->uart_out != "Hi!") {
        printf("FAIL station 1 UART TX produced '%s'\n", h->uart_out.c_str());
        return 1;
    }

    h->uart_in.push_back('A');
    h->uart_in.push_back('B');
    h->uart_in.push_back('C');
    RingFrame k1, k2, k3;
    if (!h->wait_frame(k1) || !h->wait_frame(k2) ||
        k1.words.size() != 2 || k1.words[0] != 0x0111 || k1.words[1] != 'A' ||
        k2.words.size() != 2 || k2.words[0] != 0x0111 || k2.words[1] != 'B') {
        printf("FAIL station 1 UART RX OP_KEY A/B mismatch\n");
        return 1;
    }
    h->ticks(15000);
    if (!h->rx_frames.empty()) {
        printf("FAIL station 1 sent 3rd OP_KEY before OP_CREDIT arrived\n");
        return 1;
    }
    h->send_frame({0x1012}); // OP_CREDIT
    if (!h->wait_frame(k3) || k3.words.size() != 2 ||
        k3.words[0] != 0x0111 || k3.words[1] != 'C') {
        printf("FAIL station 1 did not release 'C' after OP_CREDIT\n");
        return 1;
    }

    // 3. Station 2 (strap 01): 19-wire Shugart SA850 8-inch floppy
    h->send_frame({0x2030, 0x0000}); // OP_SIZE drive 0
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0230 || fr.words[1] != 1232) {
        printf("FAIL station 2 OP_SIZE drive 0 returned %u\n",
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }
    h->send_frame({0x2030, 0x1000}); // OP_SIZE empty drive 1 (READY#=1)
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0230 || fr.words[1] != 0) {
        printf("FAIL station 2 OP_SIZE empty drive 1 returned %u\n",
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }

    // OP_READ block 0x002B (forces TRK00# recalibrate from cyl 5->0, then seek 0->2)
    h->send_frame({0x2031, rd_blk});
    if (!h->wait_frame(fr, 10000000ull) || fr.words.size() != 513 ||
        fr.words[0] != 0x0232) {
        printf("FAIL station 2 OP_READ frame size %zu\n", fr.words.size());
        return 1;
    }
    if (h->floppy.cyl[0] != 2 || h->floppy.step_pulses < 7) {
        printf("FAIL station 2 Shugart head cyl=%d pulses=%d (expected cyl 2, >=7 pulses)\n",
               h->floppy.cyl[0], h->floppy.step_pulses);
        return 1;
    }
    for (int w = 0; w < 512; w++) {
        uint16_t want = (uint16_t)(h->floppy.disks[0][rd_blk * 1024 + w * 2] |
                                  (h->floppy.disks[0][rd_blk * 1024 + w * 2 + 1] << 8));
        if (fr.words[1 + w] != want) {
            printf("FAIL station 2 OP_READ word %d got %04x want %04x\n",
                   w, fr.words[1 + w], want);
            return 1;
        }
    }

    // OP_WRITE block 0x0015 (cyl 1, side 0, sec 5) and read back after seek
    const uint16_t wr_blk = 0x0015;
    std::vector<uint16_t> wr_req;
    wr_req.push_back(0x2033);
    wr_req.push_back(wr_blk);
    for (int w = 0; w < 512; w++)
        wr_req.push_back((uint16_t)((w * 0x0311u) ^ 0xa5c3u));
    h->send_frame(wr_req);
    if (!h->wait_frame(fr, 10000000ull) || fr.words.size() != 2 ||
        fr.words[0] != 0x0234) {
        printf("FAIL station 2 OP_WRITE did not return OP_OK\n");
        return 1;
    }
    // Seek back to 0x002B and then read 0x0015 to verify write persisted on media
    h->send_frame({0x2031, rd_blk});
    if (!h->wait_frame(fr, 10000000ull) || fr.words.size() != 513) return 1;
    h->send_frame({0x2031, wr_blk});
    if (!h->wait_frame(fr, 10000000ull) || fr.words.size() != 513 ||
        fr.words[0] != 0x0232) {
        printf("FAIL station 2 OP_READ of written block failed\n");
        return 1;
    }
    for (int w = 0; w < 512; w++) {
        uint16_t want = wr_req[2 + w];
        if (fr.words[1 + w] != want) {
            printf("FAIL station 2 OP_WRITE readback word %d got %04x want %04x\n",
                   w, fr.words[1 + w], want);
            return 1;
        }
    }

    // 4. Station 3 (strap 10): PS/2 Set-2 keyboard + 5-wire quadrature mouse
    // Full 8-byte shifted+$E0-extended key burst (Shift + Up Arrow make/break)!
    h->ps2_send(0x12);
    h->ps2_send(0xe0);
    h->ps2_send(0x75);
    h->ps2_send(0xe0);
    h->ps2_send(0xf0);
    h->ps2_send(0x75);
    h->ps2_send(0xf0);
    h->ps2_send(0x12);
    h->ticks(15000);
    // Plus normal key make/break ('1' = 0x16)
    h->ps2_send(0x16);
    h->ps2_send(0xf0);
    h->ps2_send(0x16);

    const uint16_t want_keys[6][2] = {
        {42, 1}, {103, 1}, {103, 0}, {42, 0}, {2, 1}, {2, 0}
    };
    for (int i = 0; i < 6; i++) {
        if (!h->wait_frame(fr) || fr.words.size() != 4 ||
            fr.words[0] != 0x0320 || fr.words[1] != 1 ||
            fr.words[2] != want_keys[i][0] || fr.words[3] != want_keys[i][1]) {
            printf("FAIL station 3 PS/2 event %d got (%04x: %u,%u,%u) want (1,%u,%u)\n",
                   i,
                   fr.words.empty() ? 0 : fr.words[0],
                   fr.words.size() > 1 ? fr.words[1] : 999,
                   fr.words.size() > 2 ? fr.words[2] : 999,
                   fr.words.size() > 3 ? fr.words[3] : 999,
                   want_keys[i][0], want_keys[i][1]);
            return 1;
        }
    }

    // Quadrature mouse: +5 X, +3 Y + button click!
    h->quad_steps(5, 3);
    h->ticks(BTN_TICKS);
    h->top.m_btn = 1;
    h->ticks(BTN_TICKS);
    h->top.m_btn = 0;
    h->ticks(BTN_TICKS);

    const uint16_t want_mouse[5][3] = {
        {3, 0, (uint16_t)(5 * INIT_STEP)},
        {3, 1, (uint16_t)(3 * INIT_STEP)},
        {0, 0, 0},
        {1, 0x0110, 1},
        {1, 0x0110, 0}
    };
    for (int i = 0; i < 5; i++) {
        if (!h->wait_frame(fr) || fr.words.size() != 4 ||
            fr.words[0] != 0x0320 ||
            fr.words[1] != want_mouse[i][0] ||
            fr.words[2] != want_mouse[i][1] ||
            fr.words[3] != want_mouse[i][2]) {
            printf("FAIL station 3 mouse event %d got (%u,%u,%u) want (%u,%u,%u)\n",
                   i,
                   fr.words.size() > 1 ? fr.words[1] : 999,
                   fr.words.size() > 2 ? fr.words[2] : 999,
                   fr.words.size() > 3 ? fr.words[3] : 999,
                   want_mouse[i][0], want_mouse[i][1], want_mouse[i][2]);
            return 1;
        }
    }

#ifdef TOP_STATION8
    // 5A. Live Hot-Patch A on 8-bit Station 3's 2114A RAM (XT $0440 = byte $880):
    //     : set-step ( new -- old ) mouse-step @ swap mouse-step ! ;
    //     mouse-step is at $204c (VAR_BASE + $04c -> byte $84c):
    h->send_frame({0x3004, 0x0440, 0xb04c, 0x6010, 0xf04c, 0x7403});
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0304 || fr.words[1] != 4) {
        printf("FAIL station 3 OP_POKE returned count %u\n",
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }
    h->send_frame({0x3005, 32, 0x0440});
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0305 || fr.words[1] != INIT_STEP) {
        printf("FAIL station 3 OP_CALL returned %u (want old step %d)\n",
               fr.words.size() < 2 ? 0 : fr.words[1], INIT_STEP);
        return 1;
    }
    h->quad_steps(2, 0);
    h->ticks(BTN_TICKS);
    if (!h->wait_frame(fr) || fr.words.size() != 4 ||
        fr.words[1] != 3 || fr.words[2] != 0 || fr.words[3] != (uint16_t)(5 * INIT_STEP + 64)) {
        printf("FAIL hot-patched station 3 mouse X got %u (want %d)\n",
               fr.words.size() > 3 ? fr.words[3] : 0, 5 * INIT_STEP + 64);
        return 1;
    }
    if (!h->wait_frame(fr) || fr.words.size() != 4 || fr.words[1] != 0) {
        printf("FAIL hot-patched station 3 missing SYN\n");
        return 1;
    }

    // Continuous lopsided sweep (+150 X, +95 Y at 1200 clocks/step with no pause):
    // verify Station 3 streams intermediate SYN updates mid-motion AND loses
    // zero quadrature edges across 6+ live reports (5184, 3232).
    h->quad_steps(150, 95);
    size_t mid_sweep_frames = h->rx_frames.size();
    if (mid_sweep_frames < 9) {
        printf("FAIL station 3 starved updates during continuous motion (%zu frames)\n",
               mid_sweep_frames);
        return 1;
    }
    h->ticks(BTN_TICKS);
    uint16_t sweep_x = 0, sweep_y = 0;
    int sweep_syns = 0;
    while (!h->rx_frames.empty()) {
        RingFrame ev = h->rx_frames.front();
        h->rx_frames.pop_front();
        if (ev.words.size() == 4 && ev.words[0] == 0x0320) {
            if (ev.words[1] == 3 && ev.words[2] == 0) sweep_x = ev.words[3];
            if (ev.words[1] == 3 && ev.words[2] == 1) sweep_y = ev.words[3];
            if (ev.words[1] == 0) sweep_syns++;
        }
    }
    if (sweep_x != (uint16_t)(5 * INIT_STEP + 64 + 150 * 32) ||
        sweep_y != (uint16_t)(3 * INIT_STEP + 95 * 32) || sweep_syns < 4) {
        printf("FAIL station 3 continuous sweep ended at (%u,%u) with %d SYNs (want 5184,3232)\n",
               sweep_x, sweep_y, sweep_syns);
        return 1;
    }

    // 5B. Live Hot-Patch B on unstrapped 8-bit Station 4 (strap 11 -> kind 4):
    //     Parallel instrument port driving 8 bits onto 74LS374 pout[7:0]
    //     (ext_obs[10:3]) and reading 4 status lines on gpio[6:3] (ext_drv[14:11])!
    const uint16_t xt_rx_word  = sym_of(syms, "rx-word");
    const uint16_t xt_rx_drain = sym_of(syms, "rx-drain");
    const uint16_t xt_reply_b  = sym_of(syms, "reply-b");
    const uint16_t xt_noop_fr  = sym_of(syms, "noop-frame");
    const uint16_t sk_off      = 0x048; // station-kind ($2048 -> byte $848)
    const uint16_t of_lo_off   = 0x040; // 'on-frame-lo ($2040 -> byte $840)
    const uint16_t of_hi_off   = 0x041; // 'on-frame-hi ($2041 -> byte $841)

    std::vector<uint16_t> patch4 = {
        0x4004,                               // header: station 4, OP_POKE ($04)
        0x0440,                               // target RAM XT $0440 (byte $880)
        // Word 1 at $0440: : inst-frame ( dst8 last? op -- )
        0x6404,                               // 0440: dup
        0x8050,                               // 0441: h# 50
        0x649c,                               // 0442: =
        0x2453,                               // 0443: 0branch -> $0453 (else)
        0x600c,                               // 0444: drop (op)
        0x600c,                               // 0445: drop (last?)
        (uint16_t)(0x4000 | xt_rx_word),      // 0446: call rx-word ( dst8 lo hi last? )
        (uint16_t)(0x4000 | xt_rx_drain),     // 0447: call rx-drain ( dst8 lo hi )
        0x600c,                               // 0448: drop (hi) -> ( dst8 lo )
        0x8003,                               // 0449: P-LAT ($03)
        0x6208,                               // 044a: io! -> latch byte onto pout[7:0]
        0x8051,                               // 044b: reply op $51
        0x8004,                               // 044c: P-PIN ($04)
        0x64f0,                               // 044d: io@ -> {gpio[7:2], tx_act, rx_full}
        0x8003,                               // 044e: d# 3
        0x60cc,                               // 044f: rshift
        0x800f,                               // 0450: h# 0f
        0x644c,                               // 0451: and
        (uint16_t)(0x0000 | xt_reply_b),      // 0452: jmp reply-b
        (uint16_t)(0x0000 | xt_noop_fr),      // 0453: jmp noop-frame
        // Word 2 at $0454: : inst-init ( kind -- old-kind )
        0x8001,                               // 0454: d# 1 (lat_oe = 1)
        0x8004,                               // 0455: P-PIN ($04)
        0x6208,                               // 0456: io!
        (uint16_t)(0xb000 | sk_off),          // 0457: station-kind @
        0x6010,                               // 0458: swap
        (uint16_t)(0xf000 | sk_off),          // 0459: station-kind !
        0x8040,                               // 045a: h# 40
        (uint16_t)(0xf000 | of_lo_off),       // 045b: 'on-frame-lo !
        0x8004,                               // 045c: h# 04
        (uint16_t)(0xf000 | of_hi_off),       // 045d: 'on-frame-hi !
        0x7403                                // 045e: exit
    };

    h->send_frame(patch4);
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0404 || fr.words[1] != 31) {
        printf("FAIL station 4 OP_POKE returned count %u (want 31)\n",
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }

    h->send_frame({0x4005, 7, 0x0454});
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0405 || fr.words[1] != 4) {
        printf("FAIL station 4 OP_CALL returned %u (want old kind 4)\n",
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }
#else
    // 5A. Live Hot-Patch A: OP_POKE + OP_CALL on Station 3's 2114A RAM ($2040)
    //     : set-step ( new -- old ) mouse-step @ swap mouse-step ! ;
    //     mouse-step is at $2018 (VAR_BASE + $018):
    //       0xb018  mouse-step @
    //       0x6010  swap
    //       0xf018  mouse-step !
    //       0x7403  exit
    h->send_frame({0x3004, 0x2040, 0xb018, 0x6010, 0xf018, 0x7403});
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0304 || fr.words[1] != 4) {
        printf("FAIL station 3 OP_POKE returned count %u\n",
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }
    h->send_frame({0x3005, 32, 0x2040}); // OP_CALL: set mouse-step = 32, return old 16
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0305 || fr.words[1] != 16) {
        printf("FAIL station 3 OP_CALL returned %u (want old step 16)\n",
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }
    // Move +2 X steps live without reset -> should jump from 80 to 80 + 2*32 = 144!
    h->quad_steps(2, 0);
    h->ticks(512);
    if (!h->wait_frame(fr) || fr.words.size() != 4 ||
        fr.words[1] != 3 || fr.words[2] != 0 || fr.words[3] != 144) {
        printf("FAIL hot-patched station 3 mouse X got %u (want 144)\n",
               fr.words.size() > 3 ? fr.words[3] : 0);
        return 1;
    }
    if (!h->wait_frame(fr) || fr.words.size() != 4 || fr.words[1] != 0) {
        printf("FAIL hot-patched station 3 missing SYN\n");
        return 1;
    }

    // 5B. Live Hot-Patch B: Download a brand-new hardware personality onto
    //     unstrapped Station 4 (strap 11 -> booted as blank GPIO kind 4)!
    //     Personality: parallel instrument port driving 8 bits onto gpio[10:3]
    //     and reading 4 status lines from gpio[14:11] on custom ring opcode $50!
    const uint16_t xt_dev_rd   = sym_of(syms, "dev@");
    const uint16_t xt_dev_wr   = sym_of(syms, "dev!");
    const uint16_t xt_rx_item  = sym_of(syms, "rx-item");
    const uint16_t xt_rx_drain = sym_of(syms, "rx-drain");
    const uint16_t xt_reply1   = sym_of(syms, "reply-1");
    const uint16_t xt_noop_fr  = sym_of(syms, "noop-frame");

    // Word 1 at $2040: : inst-frame ( dst12 last? op -- )
    //   dup $50 = if
    //       drop  rx-item rx-drain   ( dst12 val )
    //       3 lshift  4 dev!         ( dst12 )       \ drive gpio[10:3]
    //       $51  4 dev@ 11 rshift $f and  reply-1 exit
    //   then
    //   jmp noop-frame ;
    std::vector<uint16_t> patch4 = {
        0x4004,                               // header: station 4, OP_POKE ($04)
        0x2040,                               // target RAM address $2040
        0x6404,                               // 2040: dup
        0x8050,                               // 2041: h# 50
        0x649c,                               // 2042: =
        0x3055,                               // 2043: 0branch -> $2055 (else)
        0x600c,                               // 2044: drop (op)
        0x600c,                               // 2045: drop (last?)
        (uint16_t)(0x4000 | xt_rx_item),      // 2046: call rx-item ( dst12 val last? )
        (uint16_t)(0x4000 | xt_rx_drain),     // 2047: call rx-drain ( dst12 val )
        0x8003,                               // 2048: d# 3
        0x60dc,                               // 2049: lshift
        0x8004,                               // 204a: P-GPIO0 ($04)
        (uint16_t)(0x4000 | xt_dev_wr),       // 204b: call dev!
        0x8051,                               // 204c: reply op $51
        0x8004,                               // 204d: P-GPIO0 ($04)
        (uint16_t)(0x4000 | xt_dev_rd),       // 204e: call dev@
        0x800b,                               // 204f: d# 11
        0x60cc,                               // 2050: rshift
        0x800f,                               // 2051: h# 0f
        0x644c,                               // 2052: and
        (uint16_t)(0x4000 | xt_reply1),       // 2053: call reply-1
        0x7403,                               // 2054: exit
        (uint16_t)(0x0000 | xt_noop_fr),      // 2055: jmp noop-frame
        // Word 2 at $2056: : inst-init ( kind -- old-kind )
        //   $07f8 5 dev!                     \ P-GPIO-OE0: gpio[10:3] outputs
        //   station-kind @  swap station-kind !
        //   $2040 'on-frame ! ;
        0x87f8,                               // 2056: h# 07f8
        0x8005,                               // 2057: P-GPIO-OE0 ($05)
        (uint16_t)(0x4000 | xt_dev_wr),       // 2058: call dev!
        0xb014,                               // 2059: station-kind @ ($2014)
        0x6010,                               // 205a: swap
        0xf014,                               // 205b: station-kind ! ($2014)
        0x9002,                               // 205c: $2000 (2 << 12)
        0xc040,                               // 205d: + $40 -> $2040
        0xf010,                               // 205e: 'on-frame ! ($2010)
        0x7403                                // 205f: exit
    };

    h->send_frame(patch4);
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0404 || fr.words[1] != 32) {
        printf("FAIL station 4 OP_POKE returned count %u (want 32)\n",
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }

    // Activate new personality via OP_CALL ($05): arg = 7 (new kind), xt = $2056
    h->send_frame({0x4005, 7, 0x2056});
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0405 || fr.words[1] != 4) {
        printf("FAIL station 4 OP_CALL returned %u (want old kind 4)\n",
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }
#endif

    // Verify OP_INFO on Station 4 now reports custom station-kind = 7!
    h->send_frame({0x4002});
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0402 || fr.words[1] != 7) {
        printf("FAIL hot-patched station 4 OP_INFO returned %u (want 7)\n",
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }

    // Drive external status nibble 0xA onto Station 4 gpio[14:11] and send
    // custom opcode $50 with byte 0xA5 -> verify gpio[10:3] == 0xA5 and reply == 0xA!
    h->top.ext_drv_en = (0xfu << 11);
    h->top.ext_drv    = (0xau << 11);
    h->send_frame({0x4050, 0x00a5});
    if (!h->wait_frame(fr) || fr.words.size() != 2 ||
        fr.words[0] != 0x0451 || fr.words[1] != 0x000a) {
        printf("FAIL hot-patched station 4 custom op $50 returned %04x %04x\n",
               fr.words.empty() ? 0 : fr.words[0],
               fr.words.size() < 2 ? 0 : fr.words[1]);
        return 1;
    }
    uint8_t driven_byte = (uint8_t)((h->top.ext_obs >> 3) & 0xff);
    if (driven_byte != 0xa5) {
        printf("FAIL hot-patched station 4 drove gpio[10:3]=%02x (want a5)\n",
               driven_byte);
        return 1;
    }

    printf("ok   4-station universal 2716 ROM: UART, 19-wire Shugart SA850, PS/2+quadrature mouse and live 2114A RAM hot-patching verified (%llu cycles)\n",
           (unsigned long long)h->cycles);
    return 0;
}
