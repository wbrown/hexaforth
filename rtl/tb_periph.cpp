// tb_periph.cpp - Differential Verilator test bench for the 40-pin
// nibble-serial 16-bit Hexaforth peripheral controller ULA (rtl/ula_periph.v)
// connected through its 7-pin nibble bus to ttl_periph_mem and through its
// GPIO pins (gpio[2:0] 8N1 UART) to the session harness.
//
//   tb_periph cases CASES-16.bin
//   tb_periph run IMAGE.hex

#include "Vula_periph_test_board.h"
#include "Vula_periph_test_board___024root.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static const size_t CELLS = 65536;
static const size_t MEM   = CELLS * 2;
static const uint64_t CELL_MASK = 0xffffull;

struct Machine {
    Vula_periph_test_board top;
    std::vector<uint8_t> in, out;
    size_t in_at = 0;
    uint64_t cycles = 0, executed = 0;

    // 8N1 UART bit-banger state for gpio[0] (RXD) and gpio[1] (TXD).
    int tx_bit_state = 0;
    uint8_t tx_shift = 0;

    int rx_bit_state = 0;
    uint8_t rx_cur = 0;

    Machine() {
        top.clk = 0;
        top.rst = 1;
        top.start_pc = 0;
        top.uart_rxd_in = 1;
        top.rin_d = 0;
        top.rin_last = 0;
        top.rin_valid = 0;
        top.rout_ready = 1;
        top.gpio_drv = 0;
        top.gpio_drv_en = 0;
    }

    bool halted() const {
        return top.rootp->ula_periph_test_board__DOT__dut__DOT__halted_q != 0;
    }

    int dsp() const {
        return top.rootp->ula_periph_test_board__DOT__dut__DOT__dsp;
    }

    int rsp() const {
        return top.rootp->ula_periph_test_board__DOT__dut__DOT__rsp;
    }

    int64_t dcell(int i) const {
        int sp = dsp();
        if (i == sp - 1)
            return top.rootp->ula_periph_test_board__DOT__dut__DOT__T;
        return top.rootp->ula_periph_test_board__DOT__pmem__DOT__dst_m[i & 0xff];
    }

    int64_t rcell(int i) const {
        int sp = rsp();
        if (i == sp - 1)
            return top.rootp->ula_periph_test_board__DOT__dut__DOT__R;
        return top.rootp->ula_periph_test_board__DOT__pmem__DOT__rst_m[i & 0xff];
    }

    void load_mem(const uint8_t *src, size_t len) {
        for (size_t i = 0; i < CELLS; i++) {
            uint16_t w = 0;
            if (i * 2 + 1 < len)
                w = (uint16_t)(src[i * 2] | (src[i * 2 + 1] << 8));
            else if (i * 2 < len)
                w = src[i * 2];
            top.rootp->ula_periph_test_board__DOT__pmem__DOT__ram_m[i] = w;
        }
    }

    void dump_mem(uint8_t *dst, size_t len) const {
        for (size_t i = 0; i * 2 < len && i < CELLS; i++) {
            uint16_t w = top.rootp->ula_periph_test_board__DOT__pmem__DOT__ram_m[i];
            dst[i * 2] = (uint8_t)(w & 0xff);
            if (i * 2 + 1 < len)
                dst[i * 2 + 1] = (uint8_t)((w >> 8) & 0xff);
        }
    }

    void tick() {
        // Drive 8N1 UART RXD onto gpio[0] at baud_div = 0 (1 clock/bit).
        if (!top.rst) {
            if (rx_bit_state == 0) {
                if (in_at < in.size() && top.uart_rts_out) {
                    rx_cur = in[in_at++];
                    top.uart_rxd_in = 0; // start bit
                    rx_bit_state = 1;
                } else {
                    top.uart_rxd_in = 1;
                }
            } else if (rx_bit_state <= 8) {
                top.uart_rxd_in = (rx_cur >> (rx_bit_state - 1)) & 1;
                rx_bit_state++;
            } else if (rx_bit_state == 9) {
                top.uart_rxd_in = 1; // stop bit
                rx_bit_state = 10;
            } else {
                top.uart_rxd_in = 1; // 1 guard bit for RTS update
                rx_bit_state = 0;
            }
        } else {
            top.uart_rxd_in = 1;
        }

        top.clk = 0;
        top.eval();

        // Sample 8N1 UART TXD off gpio[1] before posedge clk shifts sr_tx_sh.
        if (!top.rst) {
            int txd = top.uart_txd_out & 1;
            if (tx_bit_state == 0) {
                if (txd == 0) {
                    tx_shift = 0;
                    tx_bit_state = 1;
                }
            } else if (tx_bit_state <= 8) {
                tx_shift |= (uint8_t)(txd << (tx_bit_state - 1));
                tx_bit_state++;
            } else {
                if (txd == 1)
                    out.push_back(tx_shift);
                tx_bit_state = 0;
            }
            if (top.rootp->ula_periph_test_board__DOT__dut__DOT__exec_q)
                executed++;
        }

        top.clk = 1;
        top.eval();
        if (!top.rst) cycles++;
    }

    void reset(uint16_t pc) {
        top.rst = 1;
        top.start_pc = pc;
        top.uart_rxd_in = 1;
        tx_bit_state = 0;
        rx_bit_state = 0;
        // Ensure rst_nib starts aligned at 0 and clocks all 4 nibbles of start_pc.
        top.rootp->ula_periph_test_board__DOT__pmem__DOT__rst_nib = 0;
        for (int i = 0; i < 4; i++) {
            top.clk = 0; top.eval();
            top.clk = 1; top.eval();
        }
        top.rst = 0;
        top.eval();
        out.clear();
        in_at = 0;
    }

    bool run(uint64_t limit) {
        for (uint64_t i = 0; i < limit && !halted(); i++) tick();
        // Let any in-flight 10-bit UART TX byte finish shifting out on gpio[1].
        for (int drain = 0; drain < 16 && (tx_bit_state != 0 ||
             top.rootp->ula_periph_test_board__DOT__dut__DOT__sr_tx_busy); drain++) {
            tick();
        }
        return halted();
    }
};

static uint32_t u32(FILE *f) {
    uint32_t v = 0;
    if (fread(&v, 4, 1, f) != 1) return 0xffffffff;
    return v;
}

static std::vector<uint8_t> bytes(FILE *f, size_t n) {
    std::vector<uint8_t> v(n);
    if (n && fread(v.data(), 1, n, f) != n) v.clear();
    return v;
}

static int run_cases(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 2; }
    Machine *m = new Machine;
    std::vector<uint8_t> got_mem(MEM);
    int total = 0, failed = 0;
    for (;;) {
        uint32_t n = u32(f);
        if (n == 0xffffffff) break;
        std::vector<uint8_t> label = bytes(f, n);
        uint32_t eip = u32(f);
        uint32_t mem_len = u32(f);
        std::vector<uint8_t> image = bytes(f, mem_len);
        m->in = bytes(f, u32(f));
        int32_t sp = (int32_t)u32(f), rsp = (int32_t)u32(f);
        std::vector<int64_t> want_d(sp > 0 ? sp : 0), want_r(rsp > 0 ? rsp : 0);
        if (!want_d.empty()) fread(want_d.data(), 8, want_d.size(), f);
        if (!want_r.empty()) fread(want_r.data(), 8, want_r.size(), f);
        std::vector<uint8_t> want_out = bytes(f, u32(f));
        std::vector<uint8_t> want_mem = bytes(f, mem_len);

        if (mem_len > MEM) continue;
        total++;
        m->load_mem(image.data(), mem_len);
        std::vector<uint8_t> saved_in = m->in;
        m->reset((uint16_t)eip);
        m->in = saved_in;

        std::string problem;
        if (!m->run(2000000)) problem += " did not halt;";
        if (m->dsp() != (sp & 0xff)) problem += " data depth;";
        else for (int i = 0; i < sp; i++)
            if ((m->dcell(i) ^ want_d[i]) & CELL_MASK) { problem += " data stack;"; break; }
        if (m->rsp() != (rsp & 0xff)) problem += " return depth;";
        else for (int i = 0; i < rsp; i++)
            if ((m->rcell(i) ^ want_r[i]) & CELL_MASK) { problem += " return stack;"; break; }
        m->dump_mem(got_mem.data(), mem_len);
        if (memcmp(got_mem.data(), want_mem.data(), mem_len)) problem += " memory;";
        if (m->out != want_out) problem += " output;";
        if (!problem.empty() && ++failed <= 20)
            printf("FAIL %.*s:%s\n", (int)label.size(), label.data(), problem.c_str());
    }
    fclose(f);
    printf("%d/%d cases match vm.c (16-bit nibble-serial ula_periph)\n",
           total - failed, total);
    printf("%.2f cycles per instruction over these cases\n",
           (double)m->cycles / (double)(m->executed ? m->executed : 1));
    return failed != 0;
}

static int run_image(const char *path) {
    Machine *m = new Machine;
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return 2; }
    std::vector<uint8_t> img(MEM, 0);
    char line[64];
    for (size_t at = 0; fgets(line, sizeof line, f) && at + 4 <= MEM; at += 4) {
        uint32_t v = (uint32_t)strtoul(line, 0, 16);
        memcpy(&img[at], &v, 4);
    }
    fclose(f);
    m->load_mem(img.data(), MEM);

    std::vector<uint8_t> input;
    for (int c; (c = getchar()) != EOF;) input.push_back((uint8_t)c);
    m->reset(0);
    m->in = input;

    bool ok = m->run(500000000ull);
    fwrite(m->out.data(), 1, m->out.size(), stdout);
    fprintf(stderr, "\n%s after %llu cycles, %llu instructions: %.3f cycles per instruction\n",
            ok ? "halted" : "stopped",
            (unsigned long long)m->cycles,
            (unsigned long long)m->executed,
            (double)m->cycles / (double)(m->executed ? m->executed : 1));
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    if (argc == 3 && !strcmp(argv[1], "cases")) return run_cases(argv[2]);
    if (argc == 3 && !strcmp(argv[1], "run"))   return run_image(argv[2]);
    fprintf(stderr, "usage: tb_periph cases CASES-16.bin | tb_periph run IMAGE.hex\n");
    return 2;
}
