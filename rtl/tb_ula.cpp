// tb_ula.cpp - Differential Verilator test bench for the bit-sliced 40-pin ULA
// CPU board (ula_test_board: W/4 copies of ula_slice4, 1 copy of ula_ctrl,
// 2*(W/4) discrete 2148 1Kx4 stack SRAMs, 4 discrete 74LS193 stack counters,
// and 74S373 address latches across a multiplexed AD[W-1:0] bus).
//
//   tb_ula cases CASES.bin
//   tb_ula run IMAGE.hex [DISK.img [MEMORY.out]]

#include "Vula_test_board.h"
#include "Vula_test_board___024root.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifndef W
#define W 64
#endif
#ifndef AB
#define AB 14
#endif
#ifndef MSEC
#define MSEC 1200
#endif

#define NS (W / 4)
static const size_t CELLS = (size_t)1 << AB;
static const size_t MEM = CELLS * (W / 8);
static const uint64_t CELL_MASK = W == 64 ? ~0ull : (1ull << W) - 1;

#define MARK            30
#define ASK             29
#define GIVE            28
#define DISK_BLOCK      1024
#define DISK_BLOCK_BITS 12

struct Mark { uint64_t cycles, executed; };

// Assemble one W-bit cell out of NS 4-bit nibbles across the generated slices.
#define SLICE_SYM(idx, field) \
    ula_test_board__DOT__cpu_bus__DOT__slices__BRA__##idx##__KET____DOT__##field

#define SLICE_NIB(r, idx, field) \
    (((uint64_t)((r)->SLICE_SYM(idx, field) & 0xf)) << (4 * (idx)))

#define SLICE_ARR(r, idx, field, a) \
    (((uint64_t)((r)->SLICE_SYM(idx, field)[a] & 0xf)) << (4 * (idx)))

#if NS == 4
#define EACH_NIB(r, field) \
    (SLICE_NIB(r, 0, field) | SLICE_NIB(r, 1, field) | \
     SLICE_NIB(r, 2, field) | SLICE_NIB(r, 3, field))
#define EACH_ARR(r, field, a) \
    (SLICE_ARR(r, 0, field, a) | SLICE_ARR(r, 1, field, a) | \
     SLICE_ARR(r, 2, field, a) | SLICE_ARR(r, 3, field, a))
#elif NS == 8
#define EACH_NIB(r, field) \
    (SLICE_NIB(r, 0, field) | SLICE_NIB(r, 1, field) | \
     SLICE_NIB(r, 2, field) | SLICE_NIB(r, 3, field) | \
     SLICE_NIB(r, 4, field) | SLICE_NIB(r, 5, field) | \
     SLICE_NIB(r, 6, field) | SLICE_NIB(r, 7, field))
#define EACH_ARR(r, field, a) \
    (SLICE_ARR(r, 0, field, a) | SLICE_ARR(r, 1, field, a) | \
     SLICE_ARR(r, 2, field, a) | SLICE_ARR(r, 3, field, a) | \
     SLICE_ARR(r, 4, field, a) | SLICE_ARR(r, 5, field, a) | \
     SLICE_ARR(r, 6, field, a) | SLICE_ARR(r, 7, field, a))
#else
#define EACH_NIB(r, field) \
    (SLICE_NIB(r, 0, field)  | SLICE_NIB(r, 1, field)  | \
     SLICE_NIB(r, 2, field)  | SLICE_NIB(r, 3, field)  | \
     SLICE_NIB(r, 4, field)  | SLICE_NIB(r, 5, field)  | \
     SLICE_NIB(r, 6, field)  | SLICE_NIB(r, 7, field)  | \
     SLICE_NIB(r, 8, field)  | SLICE_NIB(r, 9, field)  | \
     SLICE_NIB(r, 10, field) | SLICE_NIB(r, 11, field) | \
     SLICE_NIB(r, 12, field) | SLICE_NIB(r, 13, field) | \
     SLICE_NIB(r, 14, field) | SLICE_NIB(r, 15, field))
#define EACH_ARR(r, field, a) \
    (SLICE_ARR(r, 0, field, a)  | SLICE_ARR(r, 1, field, a)  | \
     SLICE_ARR(r, 2, field, a)  | SLICE_ARR(r, 3, field, a)  | \
     SLICE_ARR(r, 4, field, a)  | SLICE_ARR(r, 5, field, a)  | \
     SLICE_ARR(r, 6, field, a)  | SLICE_ARR(r, 7, field, a)  | \
     SLICE_ARR(r, 8, field, a)  | SLICE_ARR(r, 9, field, a)  | \
     SLICE_ARR(r, 10, field, a) | SLICE_ARR(r, 11, field, a) | \
     SLICE_ARR(r, 12, field, a) | SLICE_ARR(r, 13, field, a) | \
     SLICE_ARR(r, 14, field, a) | SLICE_ARR(r, 15, field, a))
#endif

struct Slices {
    static uint64_t t(const Vula_test_board___024root *r)     { return EACH_NIB(r, slice_ula__DOT__T); }
    static uint64_t n(const Vula_test_board___024root *r)     { return EACH_NIB(r, slice_ula__DOT__N); }
    static uint64_t s3(const Vula_test_board___024root *r)    { return EACH_NIB(r, slice_ula__DOT__s3); }
    static uint64_t dwbuf(const Vula_test_board___024root *r) { return EACH_NIB(r, slice_ula__DOT__dwbuf); }
    static uint64_t dmem(const Vula_test_board___024root *r, int a) { return EACH_ARR(r, d_sram__DOT__m, a); }
    static uint64_t rr(const Vula_test_board___024root *r)    { return EACH_NIB(r, slice_ula__DOT__R); }
    static uint64_t r2(const Vula_test_board___024root *r)    { return EACH_NIB(r, slice_ula__DOT__r2); }
    static uint64_t rwbuf(const Vula_test_board___024root *r) { return EACH_NIB(r, slice_ula__DOT__rwbuf); }
    static uint64_t rmem(const Vula_test_board___024root *r, int a) { return EACH_ARR(r, r_sram__DOT__m, a); }
};

struct Machine {
    Vula_test_board top;
    std::vector<uint8_t> mem = std::vector<uint8_t>(MEM);
    std::vector<uint8_t> in, out;
    size_t in_at = 0;
    uint64_t sys_cycles = 0, executed = 0;
    uint64_t started = 0;
    bool timing = false;
    std::vector<Mark> marks;
    std::vector<std::vector<uint8_t>> disks;
    std::vector<bool> written;
    int asked = -1;
    bool giving = false;
    uint8_t ask[8];

    bool taken(uint8_t c) {
        if (!timing) return false;
        if (asked < 0) {
            if (c == MARK) {
                marks.push_back({sys_cycles, executed});
                return true;
            }
            if ((c != ASK && c != GIVE) || disks.empty()) return false;
            asked = 0;
            giving = (c == GIVE);
            return true;
        }
        ask[asked++] = c;
        if (asked == 8) {
            uint64_t blk = 0, cell = 0;
            for (int i = 3; i >= 0; i--) {
                blk  = (blk << 8) | ask[i];
                cell = (cell << 8) | ask[4 + i];
            }
            size_t drive = (blk >> DISK_BLOCK_BITS) & 15;
            size_t on_disk = (blk & ((1 << DISK_BLOCK_BITS) - 1)) * DISK_BLOCK;
            size_t in_memory = (cell % CELLS) * (W / 8);
            if (giving) {
                if (drive < disks.size() && in_memory + DISK_BLOCK <= MEM) {
                    std::vector<uint8_t> &disk = disks[drive];
                    if (disk.size() < on_disk + DISK_BLOCK) disk.resize(on_disk + DISK_BLOCK);
                    memcpy(&disk[on_disk], &mem[in_memory], DISK_BLOCK);
                    written[drive] = true;
                }
            } else {
                static const std::vector<uint8_t> none;
                const std::vector<uint8_t> &disk = drive < disks.size() ? disks[drive] : none;
                for (size_t i = 0; i < DISK_BLOCK && in_memory + i < MEM; i++)
                    mem[in_memory + i] = on_disk + i < disk.size() ? disk[on_disk + i] : 0;
            }
            asked = -1;
        }
        return true;
    }

    uint64_t read_cell(uint64_t a, int slot) {
        uint64_t v = 0;
        memcpy(&v, &mem[(a % CELLS) * (W / 8)], W / 8);
        if (slot) v = (v & ~0xffffull) | ((v >> (16 * slot)) & 0xffffull);
        return v;
    }

    void dot_step() {
        top.msecs = (sys_cycles - started) / MSEC;
        top.tx_ready = 1;
        top.rx_valid = in_at < in.size();
        top.rx_data = in_at < in.size() ? in[in_at] : 0;

        top.dot_clk = 0;
        top.eval();
        top.mem_rdata = top.mem_re ? read_cell(top.mem_addr, top.mem_slot) : 0;
        top.eval();

        if (top.mem_we) {
            uint64_t v = top.mem_wdata;
            memcpy(&mem[((uint64_t)top.mem_addr % CELLS) * (W / 8)], &v, W / 8);
        }
        if (top.tx_valid && !taken(top.tx_data)) out.push_back(top.tx_data);
        if (top.rx_ready) in_at++;
        if (top.cpu_exec_out) executed++;
        bool was_sys_tick = top.sys_tick_out;

        top.dot_clk = 1;
        top.eval();
        top.mem_rdata = top.mem_re ? read_cell(top.mem_addr, top.mem_slot) : 0;
        top.eval();
        if (was_sys_tick && !top.rst) sys_cycles++;
    }

    // One full CPU sys_clk period (4 dot_clk ticks).
    void tick() {
        for (int i = 0; i < 4; i++) dot_step();
    }

    void reset(uint32_t pc) {
        top.rst = 1;
        top.start_pc = pc;
        for (int i = 0; i < 5; i++) dot_step();
        top.rst = 0;
        started = sys_cycles;
        out.clear();
        in_at = 0;
    }

    bool run(uint64_t limit) {
        for (uint64_t i = 0; i < limit && !top.halted; i++) tick();
        tick(); // let any final registered store land
        return top.halted;
    }

    int dsp() const {
        return top.rootp->ula_test_board__DOT__cpu_bus__DOT__ctrl_ula__DOT__dsp;
    }

    int rsp() const {
        return top.rootp->ula_test_board__DOT__cpu_bus__DOT__ctrl_ula__DOT__rsp;
    }

    int64_t dcell(int i) const {
        int sp = dsp();
        if (i == sp - 1) return (int64_t)Slices::t(top.rootp);
        if (i == sp - 2) return (int64_t)Slices::n(top.rootp);
        if (i == sp - 3) return (int64_t)Slices::s3(top.rootp);
        if (i == sp - 4 && top.rootp->ula_test_board__DOT__cpu_bus__DOT__sdec__DOT__d_pend)
            return (int64_t)Slices::dwbuf(top.rootp);
        return (int64_t)Slices::dmem(top.rootp, i & 0xff);
    }

    int64_t rcell(int i) const {
        int sp = rsp();
        if (i == sp - 1) return (int64_t)Slices::rr(top.rootp);
        if (i == sp - 2) return (int64_t)Slices::r2(top.rootp);
        if (i == sp - 3 && top.rootp->ula_test_board__DOT__cpu_bus__DOT__sdec__DOT__r_pend)
            return (int64_t)Slices::rwbuf(top.rootp);
        return (int64_t)Slices::rmem(top.rootp, i & 0xff);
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
        std::fill(m->mem.begin(), m->mem.end(), 0);
        memcpy(m->mem.data(), image.data(), mem_len);
        m->reset(eip);
        std::string problem;
        if (!m->run(1000000)) problem += " did not halt;";
        if (m->dsp() != (sp & 0xff)) problem += " data depth;";
        else for (int i = 0; i < sp; i++)
            if ((m->dcell(i) ^ want_d[i]) & CELL_MASK) { problem += " data stack;"; break; }
        if (m->rsp() != (rsp & 0xff)) problem += " return depth;";
        else for (int i = 0; i < rsp; i++)
            if ((m->rcell(i) ^ want_r[i]) & CELL_MASK) { problem += " return stack;"; break; }
        if (memcmp(m->mem.data(), want_mem.data(), mem_len)) problem += " memory;";
        if (m->out != want_out) problem += " output;";
        if (!problem.empty() && ++failed <= 20)
            printf("FAIL %.*s:%s\n", (int)label.size(), label.data(), problem.c_str());
    }
    fclose(f);
    printf("%d/%d cases match vm.c (%d-bit, %d x ula_slice4 + ula_ctrl)\n",
           total - failed, total, W, NS);
    printf("%.2f cycles per instruction over these cases\n",
           (double)m->sys_cycles / (double)(m->executed ? m->executed : 1));
    return failed != 0;
}

static int run_image(const char *path, const char *disk, const char *memory) {
    Machine *m = new Machine;
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return 2; }
    char line[64];
    for (size_t at = 0; fgets(line, sizeof line, f) && at + 4 <= MEM; at += 4) {
        uint32_t v = strtoul(line, 0, 16);
        memcpy(&m->mem[at], &v, 4);
    }
    fclose(f);
    std::vector<std::string> disk_files;
    for (std::string rest = disk ? disk : ""; !rest.empty();) {
        size_t comma = rest.find(',');
        std::string one = rest.substr(0, comma);
        rest = comma == std::string::npos ? "" : rest.substr(comma + 1);
        f = fopen(one.c_str(), "rb");
        if (!f) { perror(one.c_str()); return 2; }
        fseek(f, 0, SEEK_END);
        std::vector<uint8_t> is(ftell(f));
        rewind(f);
        if (fread(is.data(), 1, is.size(), f) != is.size()) { perror(one.c_str()); return 2; }
        fclose(f);
        m->disks.push_back(is);
        m->written.push_back(false);
        disk_files.push_back(one);
    }
    for (int c; (c = getchar()) != EOF;) m->in.push_back((uint8_t)c);
    std::vector<uint8_t> input = m->in;
    m->reset(0);
    m->in = input;
    m->timing = true;
    bool halted = m->run(2000000000ull);
    fwrite(m->out.data(), 1, m->out.size(), stdout);
    fprintf(stderr, "\n");
    for (size_t i = 1; i < m->marks.size(); i++) {
        const Mark &a = m->marks[i - 1], &b = m->marks[i];
        fprintf(stderr, "mark %zu to %zu: %llu cycles, %llu instructions\n",
                i, i + 1,
                (unsigned long long)(b.cycles - a.cycles),
                (unsigned long long)(b.executed - a.executed));
    }
    fprintf(stderr, "%s after %llu cycles, %llu instructions: %.3f cycles per instruction\n",
            halted ? "halted" : "stopped",
            (unsigned long long)m->sys_cycles,
            (unsigned long long)m->executed,
            (double)m->sys_cycles / (double)(m->executed ? m->executed : 1));
    if (memory) {
        f = fopen(memory, "wb");
        if (!f) { perror(memory); return 2; }
        fwrite(m->mem.data(), 1, MEM, f);
        fclose(f);
    }
    for (size_t i = 0; i < m->disks.size(); i++) {
        if (!m->written[i]) continue;
        f = fopen(disk_files[i].c_str(), "wb");
        if (!f) { perror(disk_files[i].c_str()); return 2; }
        fwrite(m->disks[i].data(), 1, m->disks[i].size(), f);
        fclose(f);
    }
    return halted ? 0 : 1;
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    if (argc == 3 && !strcmp(argv[1], "cases")) return run_cases(argv[2]);
    if (argc >= 3 && argc <= 5 && !strcmp(argv[1], "run"))
        return run_image(argv[2], argc > 3 ? argv[3] : 0, argc > 4 ? argv[4] : 0);
    fprintf(stderr, "usage: tb_ula cases CASES.bin | tb_ula run IMAGE.hex [DISK.img [MEMORY.out]]\n");
    return 2;
}
