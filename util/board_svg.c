//
// board_svg OUTPUT.svg ULA_SLICE4.stat ULA_CTRL.stat ULA_VIDEO.stat
//           ULA_RING_HOST.stat ULA_HF8_CTL.stat ULA_HF8_DP.stat ULA_RING_IO.stat
//
// board_svg writes an SVG layout of the 1979 16-bit 40-pin ULA workstation
// main board and three daisy-chained ula_station8 peripheral cards on the
// 10-pin 2-bit parcel ring.  read_ula_stat reads the gate, flip-flop and pin
// counts on every ULA package from Yosys's synthesis reports.  verify_layout
// checks every component bounding box against its PCB outline and against all
// other components on that PCB.
//

#include "room.h"

typedef struct {
    long gates;
    long flops;
    long pins;
} ula_stat;

typedef struct {
    int board;
    double x, y, w, h;
    char name[48];
} placed_box;

typedef struct {
    int id;
    double x, y, w, h;
    const char* title;
} pcb_area;

static long first_number(const char* line) {
    for (const char* at = line + strspn(line, " \t"); *at; at += strspn(at, " \t")) {
        size_t word = strcspn(at, " \t\r\n");
        if (word && strspn(at, "0123456789") == word) return(strtol(at, NULL, 10));
        at += word ? word : 1;
    }
    return(0);
}

static int read_ula_stat(const char* path, ula_stat* out) {
    FILE* in = fopen(path, "r");
    if (!in) {
        perror(path);
        return(0);
    }
    long nand = 0, inv = 0, flops = 0, latches = 0, mems = 0, muls = 0, ports = 0, room = 0;
    char* line = NULL;
    while (line_of(in, &line, &room)) {
        long n = first_number(line);
        if (strstr(line, "$_NAND_")) nand = n;
        if (strstr(line, "$_NOT_")) inv = n;
        if (strstr(line, "$_DFF_")) flops += n;
        if (strstr(line, "$_DLATCH_")) latches += n;
        if (strstr(line, "$mem_v2")) mems = n;
        if (strstr(line, "$mul")) muls = n;
        if (strstr(line, "port bits") && !strstr(line, "wire")) ports = n;
    }
    fclose(in);
    free(line);
    out->gates = (4 * nand + 2 * inv + 16 * flops) / 4;
    out->flops = flops;
    out->pins = ports + 2;
    if (out->gates <= 0 || out->gates >= 1000 || latches || mems || muls || ports <= 0 || ports > 38) {
        fprintf(stderr, "%s: invalid <1,000-gate 40-pin ULA stat (gates=%ld latches=%ld mem=%ld mul=%ld sig_pins=%ld)\n",
                path, out->gates, latches, mems, muls, ports);
        return(0);
    }
    return(1);
}

typedef struct {
    placed_box* boxes;
    long count;
    long room;
    int text_err;
    pcb_area pcbs[4];
} layout_check;

static long utf8_chars(const char* s) {
    long n = 0;
    for (const unsigned char* p = (const unsigned char*)s; p && *p; p++) {
        if ((*p & 0xc0) != 0x80) n++;
    }
    return(n);
}

static double est_text_w(const char* s, double fs, int mono) {
    return((double)utf8_chars(s) * fs * (mono ? 0.62 : 0.54));
}

static void check_span(layout_check* lc, const char* s, double fs, int mono, double avail, const char* where) {
    double w = est_text_w(s, fs, mono);
    if (w > avail) {
        fprintf(stderr, "board_svg: text '%s' (est %.1fpx > %.1fpx) overflows %s\n", s, w, avail, where);
        lc->text_err = 1;
    }
}

static void fmt_comma(char* out, size_t cap, long n) {
    if (n >= 1000) snprintf(out, cap, "%ld,%03ld", n / 1000, n % 1000);
    else snprintf(out, cap, "%ld", n);
}

static void add_box_pad(layout_check* lc, int board, double x, double y, double w, double h,
                        double px, double py, const char* name) {
    ONE_MORE(lc->boxes, lc->count, lc->room);
    placed_box* b = &lc->boxes[lc->count++];
    b->board = board;
    b->x = x - px;
    b->y = y - py;
    b->w = w + 2.0 * px;
    b->h = h + 2.0 * py;
    snprintf(b->name, sizeof(b->name), "%s", name);
}

static void add_box(layout_check* lc, int board, double x, double y, double w, double h, const char* name) {
    add_box_pad(lc, board, x, y, w, h, 1.5, 3.5, name);
}

static int verify_layout(const layout_check* lc) {
    if (lc->text_err) return(0);
    for (long i = 0; i < lc->count; i++) {
        const placed_box* a = &lc->boxes[i];
        const pcb_area* p = &lc->pcbs[a->board];
        if (a->x < p->x + 4.0 || a->y < p->y + 22.0 ||
            a->x + a->w > p->x + p->w - 2.0 || a->y + a->h > p->y + p->h - 14.0) {
            fprintf(stderr, "board_svg: component '%s' (%.1f,%.1f %.1fx%.1f) steps outside PCB '%s'\n",
                    a->name, a->x, a->y, a->w, a->h, p->title);
            return(0);
        }
        for (long j = i + 1; j < lc->count; j++) {
            const placed_box* b = &lc->boxes[j];
            if (a->board != b->board) continue;
            int sep = (a->x + a->w <= b->x) || (b->x + b->w <= a->x) ||
                      (a->y + a->h <= b->y) || (b->y + b->h <= a->y);
            if (!sep) {
                fprintf(stderr, "board_svg: components '%s' and '%s' overlap on PCB '%s'\n",
                        a->name, b->name, p->title);
                return(0);
            }
        }
    }
    return(1);
}

static void fput_xml(FILE* f, const char* s) {
    for (; s && *s; s++) {
        if (*s == '&') fputs("&amp;", f);
        else if (*s == '<') fputs("&lt;", f);
        else if (*s == '>') fputs("&gt;", f);
        else if (*s == '"') fputs("&quot;", f);
        else fputc(*s, f);
    }
}

static void draw_pcb(FILE* f, layout_check* lc, double x, double y, double w, double h,
                     const char* title, const char* sub) {
    double t_fs = (w > 500.0) ? 11.0 : 10.4;
    double s_fs = (w > 500.0) ? 9.8 : 9.4;
    double used = est_text_w(title, t_fs, 1) + (sub ? est_text_w(sub, s_fs, 1) + 16.0 : 0.0);
    if (used > w - 52.0) {
        fprintf(stderr, "board_svg: PCB header '%s' + '%s' (%.1fpx > %.1fpx) collides\n",
                title, sub ? sub : "", used, w - 52.0);
        lc->text_err = 1;
    }
    fprintf(f, "  <rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" rx=\"10\" "
               "fill=\"url(#pcbGrad)\" stroke=\"#3b7d56\" stroke-width=\"2\"/>\n", x, y, w, h);
    fprintf(f, "  <rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" rx=\"7\" "
               "fill=\"none\" stroke=\"#9ecbb0\" stroke-opacity=\"0.35\" stroke-width=\"1\"/>\n",
            x + 5.0, y + 5.0, w - 10.0, h - 10.0);
    double holes[4][2] = {
        {x + 13.0, y + 13.0}, {x + w - 13.0, y + 13.0},
        {x + 13.0, y + h - 13.0}, {x + w - 13.0, y + h - 13.0}
    };
    for (int i = 0; i < 4; i++) {
        fprintf(f, "  <circle cx=\"%.1f\" cy=\"%.1f\" r=\"5.5\" fill=\"#d4a843\" stroke=\"#8c6b1f\" stroke-width=\"1\"/>\n",
                holes[i][0], holes[i][1]);
        fprintf(f, "  <circle cx=\"%.1f\" cy=\"%.1f\" r=\"2.6\" fill=\"#111820\"/>\n",
                holes[i][0], holes[i][1]);
    }
    fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" fill=\"#e8f5ec\" font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" "
               "font-size=\"%.1f\" font-weight=\"700\">",
            x + 26.0, y + 18.0, t_fs);
    fput_xml(f, title);
    fputs("</text>\n", f);
    if (sub && sub[0]) {
        fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"end\" fill=\"#a9d6b9\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"%.1f\">",
                x + w - 26.0, y + 18.0, s_fs);
        fput_xml(f, sub);
        fputs("</text>\n", f);
    }
}

static void draw_pins_tb(FILE* f, double x, double y, double w, double h, int total_pins) {
    int half = total_pins / 2;
    if (half < 2) half = 2;
    double margin = (w > 90.0) ? 8.0 : (w > 45.0 ? 5.0 : 3.5);
    double span = w - 2.0 * margin;
    double pw = (span / (double)half) * 0.48;
    if (pw > 3.2) pw = 3.2;
    if (pw < 1.3) pw = 1.3;
    fputs("    <path fill=\"#c4cfd9\" d=\"", f);
    for (int i = 0; i < half; i++) {
        double px = x + margin + ((double)i + 0.5) * (span / (double)half) - pw * 0.5;
        fprintf(f, "%sM%.2f %.2fh%.2fv3.6h-%.2fzM%.2f %.2fh%.2fv3.6h-%.2fz",
                i ? " " : "", px, y - 3.6, pw, pw, px, y + h, pw, pw);
    }
    fputs("\"/>\n", f);
}

static void draw_dip(FILE* f, layout_check* lc, int board, double x, double y, double w, double h,
                     int pins, int is_ula, int is_eprom,
                     const char* l1, const char* l2, const char* l3, const char* box_id) {
    add_box(lc, board, x, y, w, h, box_id);
    fprintf(f, "  <g id=\"%s\">\n", box_id);
    draw_pins_tb(f, x, y, w, h, pins);

    const char* fill = is_ula ? "url(#ulaBody)" : "url(#dipBody)";
    const char* stroke = is_ula ? "#d4a843" : "#56616e";
    double sw = is_ula ? 1.5 : 1.0;
    fprintf(f, "  <rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" rx=\"3\" "
               "fill=\"%s\" stroke=\"%s\" stroke-width=\"%.1f\"/>\n",
            x, y, w, h, fill, stroke, sw);

    // Pin-1 left half-moon notch and pin-1 dot.
    double cy = y + h * 0.5;
    fprintf(f, "  <path d=\"M %.1f %.1f A 4.2 4.2 0 0 1 %.1f %.1f\" fill=\"#0f141a\" stroke=\"%s\" stroke-width=\"0.9\"/>\n",
            x, cy - 4.2, x, cy + 4.2, stroke);
    fprintf(f, "  <circle cx=\"%.1f\" cy=\"%.1f\" r=\"1.6\" fill=\"%s\" fill-opacity=\"0.75\"/>\n",
            x + 6.5, y + h - 6.0, is_ula ? "#ffd97d" : "#9aa7b4");

    double tx = x + w * 0.5 + 1.5;
    if (is_eprom) {
        double wx = x + w - 16.0;
        fprintf(f, "  <circle cx=\"%.1f\" cy=\"%.1f\" r=\"9.5\" fill=\"#2a1f33\" stroke=\"#d4a843\" stroke-width=\"1.6\"/>\n",
                wx, cy);
        fprintf(f, "  <rect x=\"%.1f\" y=\"%.1f\" width=\"8.0\" height=\"8.0\" rx=\"1\" fill=\"#7a658e\" stroke=\"#cbb8de\" stroke-width=\"0.7\"/>\n",
                wx - 4.0, cy - 4.0);
        tx = x + (w - 24.0) * 0.5 + 2.0;
    }

    const char* c1 = is_ula ? "#ffe08a" : (is_eprom ? "#f3d89c" : "#e6edf3");
    const char* c2 = is_ula ? "#d7e3ec" : "#b2bec9";
    const char* c3 = is_ula ? "#83e3c3" : "#94a3b2";
    double fs1 = (w >= 140.0) ? 11.0 : (w >= 110.0 ? 10.2 : (w >= 46.0 ? 9.2 : 8.2));
    double fs2 = (w >= 140.0) ? 9.8  : (w >= 110.0 ? 9.0  : (w >= 46.0 ? 8.3 : 7.5));
    double fs3 = (w >= 140.0) ? 9.4  : 8.4;

    double avail = is_eprom ? (w - 26.0) : (w - 5.0);
    if (l1 && l2 && l3) {
        check_span(lc, l1, fs1, 1, avail, box_id);
        check_span(lc, l2, fs2, 0, avail, box_id);
        check_span(lc, l3, fs3, 1, avail, box_id);
        fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"%s\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"%.1f\" font-weight=\"700\">",
                tx, y + h * 0.30, c1, fs1);
        fput_xml(f, l1);
        fputs("</text>\n", f);
        fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"%s\" "
                   "font-family=\"system-ui,-apple-system,Segoe UI,sans-serif\" font-size=\"%.1f\">",
                tx, y + h * 0.56, c2, fs2);
        fput_xml(f, l2);
        fputs("</text>\n", f);
        fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"%s\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"%.1f\" font-weight=\"600\">",
                tx, y + h * 0.82, c3, fs3);
        fput_xml(f, l3);
        fputs("</text>\n", f);
    } else if (l1 && l2) {
        check_span(lc, l1, fs1, 1, avail, box_id);
        check_span(lc, l2, fs2, 1, avail, box_id);
        fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"%s\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"%.1f\" font-weight=\"700\">",
                tx, y + h * 0.42, c1, fs1);
        fput_xml(f, l1);
        fputs("</text>\n", f);
        fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"%s\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"%.1f\">",
                tx, y + h * 0.74, is_ula ? c3 : c2, fs2);
        fput_xml(f, l2);
        fputs("</text>\n", f);
    } else if (l1) {
        check_span(lc, l1, fs1, 1, avail, box_id);
        fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"%s\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"%.1f\" font-weight=\"700\">",
                tx, y + h * 0.58, c1, fs1);
        fput_xml(f, l1);
        fputs("</text>\n", f);
    }
    fputs("  </g>\n", f);
}

static void draw_vdip16(FILE* f, layout_check* lc, int board, double x, double y, double w, double h,
                        const char* label, const char* box_id) {
    add_box_pad(lc, board, x, y, w, h, 1.9, 1.0, box_id);
    fprintf(f, "  <g id=\"%s\">\n    <path fill=\"#c4cfd9\" d=\"", box_id);
    double margin = 3.2;
    double span = h - 2.0 * margin;
    double ph = 1.6;
    for (int i = 0; i < 8; i++) {
        double py = y + margin + ((double)i + 0.5) * (span / 8.0) - ph * 0.5;
        fprintf(f, "%sM%.2f %.2fh1.8v%.2fh-1.8zM%.2f %.2fh1.8v%.2fh-1.8z",
                i ? " " : "", x - 1.8, py, ph, x + w, py, ph);
    }
    fputs("\"/>\n", f);
    fprintf(f, "    <rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" rx=\"2\" "
               "fill=\"url(#dipBody)\" stroke=\"#56616e\" stroke-width=\"0.9\"/>\n",
            x, y, w, h);
    double cx = x + w * 0.5;
    fprintf(f, "    <path d=\"M %.1f %.1f A 2.4 2.4 0 0 0 %.1f %.1f\" fill=\"#0f141a\" stroke=\"#56616e\" stroke-width=\"0.8\"/>\n",
            cx - 2.4, y, cx + 2.4, y);
    fprintf(f, "    <text transform=\"translate(%.1f,%.1f) rotate(-90)\" text-anchor=\"middle\" fill=\"#d9e3ec\" "
               "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"7.2\" font-weight=\"700\">",
            cx + 2.4, y + h * 0.5 + 1.5);
    fput_xml(f, label);
    fputs("</text>\n  </g>\n", f);
}

static void draw_zone(FILE* f, layout_check* lc, double x, double y, double w, double h, const char* label) {
    check_span(lc, label, 9.2, 1, w - 16.0, "zone header");
    fprintf(f, "  <rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" rx=\"5\" "
               "fill=\"#0c2d1b\" fill-opacity=\"0.38\" stroke=\"#9ecbb0\" stroke-opacity=\"0.42\" "
               "stroke-dasharray=\"4,3\" stroke-width=\"1\"/>\n", x, y, w, h);
    fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" fill=\"#bfe4cc\" font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" "
               "font-size=\"9.2\" font-weight=\"700\">", x + 8.0, y + 13.5);
    fput_xml(f, label);
    fputs("</text>\n", f);
}

static void draw_zone_note(FILE* f, layout_check* lc, double zx, double zw, double y, const char* note) {
    check_span(lc, note, 8.8, 1, zw - 16.0, "zone note");
    fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"#9fe0ba\" "
               "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"8.8\">",
            zx + zw * 0.5, y);
    fput_xml(f, note);
    fputs("</text>\n", f);
}

static void draw_daughter_card(FILE* f, layout_check* lc, int card_idx, double cx, double cy,
                               const ula_stat* s_ctl, const ula_stat* s_dp, const ula_stat* s_rio,
                               const char* strap_bits, const char* role_hdr,
                               const char* conn_top, const char* conn_bot, const char* cable_note) {
    int bid = card_idx + 1;
    char title[96], sub[64], gstr[24], buf1[64], buf2[64], idbuf[48];
    long st_gates = s_ctl->gates + s_dp->gates + s_rio->gates;
    fmt_comma(gstr, sizeof(gstr), st_gates);
    snprintf(title, sizeof(title), "STATION %d • STRAP %s • %s", card_idx + 1, strap_bits, role_hdr);
    snprintf(sub, sizeof(sub), "3 ULAs • %sg", gstr);
    draw_pcb(f, lc, cx, cy, 420.0, 232.0, title, sub);

    // Left 10-pin 2-bit ring IDC header + 2-pin STRAP jumper block.
    snprintf(idbuf, sizeof(idbuf), "ST%d_RING_HDR", card_idx + 1);
    add_box(lc, bid, cx + 8.0, cy + 44.0, 20.0, 88.0, idbuf);
    fprintf(f, "  <rect x=\"%.1f\" y=\"%.1f\" width=\"20\" height=\"88\" rx=\"2\" fill=\"#22272e\" stroke=\"#c586c0\" stroke-width=\"1.4\"/>\n",
            cx + 8.0, cy + 44.0);
    for (int p = 0; p < 5; p++) {
        double py = cy + 53.0 + p * 15.0;
        fprintf(f, "  <circle cx=\"%.1f\" cy=\"%.1f\" r=\"2.1\" fill=\"#d4a843\"/>\n", cx + 14.5, py);
        fprintf(f, "  <circle cx=\"%.1f\" cy=\"%.1f\" r=\"2.1\" fill=\"#d4a843\"/>\n", cx + 21.5, py);
    }

    snprintf(idbuf, sizeof(idbuf), "ST%d_STRAP", card_idx + 1);
    add_box(lc, bid, cx + 8.0, cy + 146.0, 20.0, 44.0, idbuf);
    fprintf(f, "  <rect x=\"%.1f\" y=\"%.1f\" width=\"20\" height=\"44\" rx=\"2\" fill=\"#1b222c\" stroke=\"#e6b450\" stroke-width=\"1.2\"/>\n",
            cx + 8.0, cy + 146.0);
    fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"#ffe08a\" "
               "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"8.5\" font-weight=\"700\">%s</text>\n",
            cx + 18.0, cy + 165.0, strap_bits);
    fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"#a9d6b9\" "
               "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"7.5\">JP</text>\n",
            cx + 18.0, cy + 181.0);

    // Internal PCB bus traces on daughter card.
    fprintf(f, "  <path d=\"M %.1f %.1f L %.1f %.1f M %.1f %.1f L %.1f %.1f\" stroke=\"#4ec9b0\" stroke-width=\"2\" stroke-opacity=\"0.65\"/>\n",
            cx + 38.0, cy + 88.0, cx + 380.0, cy + 88.0,
            cx + 38.0, cy + 148.0, cx + 380.0, cy + 148.0);
    fprintf(f, "  <line x1=\"%.1f\" y1=\"%.1f\" x2=\"%.1f\" y2=\"%.1f\" stroke=\"#c586c0\" stroke-width=\"2.2\"/>\n",
            cx + 28.0, cy + 116.0, cx + 36.0, cy + 116.0);

    // Row 1: ULA-HF8-CTL, ULA-HF8-DP, 2716 2KB EPROM.
    snprintf(buf1, sizeof(buf1), "%ldg • %ldFF • %ldp", s_ctl->gates, s_ctl->flops, s_ctl->pins);
    snprintf(idbuf, sizeof(idbuf), "ST%d_HF8_CTL", card_idx + 1);
    draw_dip(f, lc, bid, cx + 36.0, cy + 36.0, 122.0, 44.0, 40, 1, 0, "ULA-HF8-CTL", buf1, NULL, idbuf);

    snprintf(buf1, sizeof(buf1), "%ldg • %ldFF • %ldp", s_dp->gates, s_dp->flops, s_dp->pins);
    snprintf(idbuf, sizeof(idbuf), "ST%d_HF8_DP", card_idx + 1);
    draw_dip(f, lc, bid, cx + 166.0, cy + 36.0, 122.0, 44.0, 40, 1, 0, "ULA-HF8-DP", buf1, NULL, idbuf);

    snprintf(idbuf, sizeof(idbuf), "ST%d_2716", card_idx + 1);
    draw_dip(f, lc, bid, cx + 296.0, cy + 36.0, 86.0, 44.0, 24, 0, 1, "2716 2KB", "periph8", NULL, idbuf);

    // Row 2: ULA-RING-IO, 4 x 2114A 1Kx4 SRAM, 74LS374 output latch.
    snprintf(buf1, sizeof(buf1), "%ldg • %ldFF • %ldp", s_rio->gates, s_rio->flops, s_rio->pins);
    snprintf(idbuf, sizeof(idbuf), "ST%d_RING_IO", card_idx + 1);
    draw_dip(f, lc, bid, cx + 36.0, cy + 96.0, 122.0, 44.0, 40, 1, 0, "ULA-RING-IO", buf1, NULL, idbuf);

    for (int r = 0; r < 4; r++) {
        snprintf(idbuf, sizeof(idbuf), "ST%d_2114_%d", card_idx + 1, r);
        draw_dip(f, lc, bid, cx + 166.0 + r * 38.0, cy + 96.0, 33.0, 44.0, 18, 0, 0, "2114", "1Kx4", NULL, idbuf);
    }
    snprintf(idbuf, sizeof(idbuf), "ST%d_LS374", card_idx + 1);
    draw_dip(f, lc, bid, cx + 322.0, cy + 96.0, 60.0, 44.0, 20, 0, 0, "74LS374", "POUT", NULL, idbuf);

    // Row 3: 2 x 74LS193 stack counters + RAM map callout.
    snprintf(idbuf, sizeof(idbuf), "ST%d_LS193_D", card_idx + 1);
    draw_dip(f, lc, bid, cx + 36.0, cy + 156.0, 56.0, 36.0, 16, 0, 0, "74LS193", "DS CNT", NULL, idbuf);
    snprintf(idbuf, sizeof(idbuf), "ST%d_LS193_R", card_idx + 1);
    draw_dip(f, lc, bid, cx + 102.0, cy + 156.0, 56.0, 36.0, 16, 0, 0, "74LS193", "RS CNT", NULL, idbuf);

    fprintf(f, "  <rect x=\"%.1f\" y=\"%.1f\" width=\"216\" height=\"36\" rx=\"4\" fill=\"#0b2617\" stroke=\"#5fa67b\" stroke-width=\"1\"/>\n",
            cx + 166.0, cy + 156.0);
    check_span(lc, "2KB 2114A: $800 Patch • $C00 1KB Buf", 8.8, 1, 208.0, "station RAM box");
    fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"#d8efe0\" "
               "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"8.8\" font-weight=\"600\">2KB 2114A: $800 Patch • $C00 1KB Buf</text>\n",
            cx + 274.0, cy + 171.0);
    fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" text-anchor=\"middle\" fill=\"#95d5ae\" "
               "font-family=\"system-ui,-apple-system,Segoe UI,sans-serif\" font-size=\"8.5\">8b ALU • 16b Forth ISA • OP_POKE hot-patch</text>\n",
            cx + 274.0, cy + 184.5);

    // Right-edge physical device connector with gold fingers.
    snprintf(idbuf, sizeof(idbuf), "ST%d_DEV_CONN", card_idx + 1);
    add_box(lc, bid, cx + 390.0, cy + 38.0, 24.0, 154.0, idbuf);
    fprintf(f, "  <rect x=\"%.1f\" y=\"%.1f\" width=\"24\" height=\"154\" rx=\"2\" fill=\"#1d2228\" stroke=\"#d4a843\" stroke-width=\"1.4\"/>\n",
            cx + 390.0, cy + 38.0);
    for (int g = 0; g < 11; g++) {
        fprintf(f, "  <rect x=\"%.1f\" y=\"%.1f\" width=\"7\" height=\"8\" fill=\"#d4a843\"/>\n",
                cx + 406.0, cy + 46.0 + g * 13.0);
    }
    snprintf(buf2, sizeof(buf2), "%s %s", conn_top, conn_bot);
    check_span(lc, buf2, 8.8, 1, 146.0, "device connector");
    fprintf(f, "  <text transform=\"translate(%.1f,%.1f) rotate(-90)\" text-anchor=\"middle\" fill=\"#ffe08a\" "
               "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"8.8\" font-weight=\"700\">",
            cx + 401.0, cy + 115.0);
    fput_xml(f, buf2);
    fputs("</text>\n", f);

    check_span(lc, cable_note, 9.0, 1, 358.0, "daughter card note");
    fprintf(f, "  <text x=\"%.1f\" y=\"%.1f\" fill=\"#b7e2c6\" font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" "
               "font-size=\"9.0\">",
            cx + 36.0, cy + 215.0);
    fput_xml(f, cable_note);
    fputs("</text>\n", f);
}

int main(int argc, char* argv[]) {
    if (argc != 9) {
        fprintf(stderr, "Usage: %s OUTPUT.svg SLICE4.stat CTRL.stat VIDEO.stat RING_HOST.stat HF8_CTL.stat HF8_DP.stat RING_IO.stat\n",
                argv[0]);
        return(1);
    }
    ula_stat sl4, ctl, vid, rhost, hctl, hdp, hrio;
    if (!read_ula_stat(argv[2], &sl4) ||
        !read_ula_stat(argv[3], &ctl) ||
        !read_ula_stat(argv[4], &vid) ||
        !read_ula_stat(argv[5], &rhost) ||
        !read_ula_stat(argv[6], &hctl) ||
        !read_ula_stat(argv[7], &hdp) ||
        !read_ula_stat(argv[8], &hrio)) {
        return(1);
    }

    layout_check lc;
    memset(&lc, 0, sizeof(lc));
    lc.pcbs[0] = (pcb_area){0, 22.0,  68.0, 752.0, 764.0, "Main Workstation PCB"};
    lc.pcbs[1] = (pcb_area){1, 838.0, 68.0, 420.0, 232.0, "Station #1 Card"};
    lc.pcbs[2] = (pcb_area){2, 838.0, 334.0, 420.0, 232.0, "Station #2 Card"};
    lc.pcbs[3] = (pcb_area){3, 838.0, 600.0, 420.0, 232.0, "Station #3 Card"};

    FILE* f = fopen(argv[1], "wb");
    if (!f) {
        perror(argv[1]);
        return(1);
    }

    long host_gates = 4 * sl4.gates + ctl.gates + vid.gates + rhost.gates;
    long total_gates = host_gates + 3 * (hctl.gates + hdp.gates + hrio.gates);

    fprintf(f, "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 1280 860\" width=\"896\" height=\"602\" role=\"img\" "
               "aria-label=\"1979 Hexaforth 16-bit 40-pin ULA workstation board and three 2-bit ring peripheral cards\">\n");
    fprintf(f, "  <defs>\n"
               "    <linearGradient id=\"pcbGrad\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\">\n"
               "      <stop offset=\"0%%\" stop-color=\"#185434\"/>\n"
               "      <stop offset=\"100%%\" stop-color=\"#0f3822\"/>\n"
               "    </linearGradient>\n"
               "    <linearGradient id=\"ulaBody\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\">\n"
               "      <stop offset=\"0%%\" stop-color=\"#262b33\"/>\n"
               "      <stop offset=\"100%%\" stop-color=\"#171a20\"/>\n"
               "    </linearGradient>\n"
               "    <linearGradient id=\"dipBody\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\">\n"
               "      <stop offset=\"0%%\" stop-color=\"#22262c\"/>\n"
               "      <stop offset=\"100%%\" stop-color=\"#15181c\"/>\n"
               "    </linearGradient>\n"
               "    <linearGradient id=\"xtalGrad\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\">\n"
               "      <stop offset=\"0%%\" stop-color=\"#e4ebf2\"/>\n"
               "      <stop offset=\"100%%\" stop-color=\"#9aa7b5\"/>\n"
               "    </linearGradient>\n"
               "  </defs>\n");

    // Outer drafting frame and legend bar.
    fprintf(f, "  <rect x=\"0\" y=\"0\" width=\"1280\" height=\"860\" rx=\"14\" fill=\"#0d131a\"/>\n");
    fprintf(f, "  <rect x=\"4\" y=\"4\" width=\"1272\" height=\"852\" rx=\"11\" fill=\"none\" stroke=\"#283646\" stroke-width=\"1.5\"/>\n");

    char tot_str[24], host_str[24], sub_left[160];
    fmt_comma(tot_str, sizeof(tot_str), total_gates);
    fmt_comma(host_str, sizeof(host_str), host_gates);

    const char* hdr_main = "1979 Hexaforth 40-Pin Single-Layer-Metal ULA Workstation & 2-Bit Ring Peripheral Cards";
    check_span(&lc, hdr_main, 15.2, 0, 720.0, "top title");
    fprintf(f, "  <text x=\"26\" y=\"30\" fill=\"#f0f6fc\" font-family=\"system-ui,-apple-system,Segoe UI,sans-serif\" "
               "font-size=\"15.2\" font-weight=\"700\">");
    fput_xml(f, hdr_main);
    fputs("</text>\n", f);

    snprintf(sub_left, sizeof(sub_left),
             "7 ULA masks (<1,000g each, 0 RAMs, 0 $mul) • 16 × 40p DIPs (%sg) • 64 × 4116 DRAM (128KB)",
             tot_str);
    const char* sub_right = "3 Identical Strapped Cards • Shared 2KB 2716 Forth EPROM";
    check_span(&lc, sub_left, 10.2, 1, 780.0, "top subtitle left");
    check_span(&lc, sub_right, 10.2, 1, 420.0, "top subtitle right");
    fprintf(f, "  <text x=\"26\" y=\"49\" fill=\"#9fb1c4\" font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" "
               "font-size=\"10.2\">");
    fput_xml(f, sub_left);
    fputs("</text>\n", f);

    // Bus color legend (top-right).
    struct { double x; const char* col; const char* txt; } leg[4] = {
        {760.0,  "#e6b450", "AD[15:0] Mux Bus"},
        {888.0,  "#4ec9b0", "CTL[10:0] / ALE"},
        {1012.0, "#e07a5f", "DS/RS Stack SRAM"},
        {1140.0, "#c586c0", "10p 2-Bit Ring"}
    };
    for (int i = 0; i < 4; i++) {
        fprintf(f, "  <line x1=\"%.1f\" y1=\"26\" x2=\"%.1f\" y2=\"26\" stroke=\"%s\" stroke-width=\"3.5\" stroke-linecap=\"round\"/>\n",
                leg[i].x, leg[i].x + 18.0, leg[i].col);
        fprintf(f, "  <text x=\"%.1f\" y=\"30\" fill=\"#d5e0eb\" font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"9.6\">%s</text>\n",
                leg[i].x + 23.0, leg[i].txt);
    }
    fprintf(f, "  <text x=\"1254\" y=\"49\" text-anchor=\"end\" fill=\"#8ee3c8\" font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" "
               "font-size=\"10.2\">%s</text>\n", sub_right);

    // ==================================================== MAIN WORKSTATION PCB
    char main_sub[80];
    snprintf(main_sub, sizeof(main_sub), "7 × 40p ULAs (%sg) • 3.92 MHz (Split 4116)", host_str);
    draw_pcb(f, &lc, 22.0, 68.0, 752.0, 764.0, "16-BIT WORKSTATION MAIN PCB (rtl/soc_ula.v)", main_sub);

    // Zone outlines on Main PCB (46px central bus alley between x=362 and x=408).
    draw_zone(f, &lc, 40.0, 102.0, 322.0, 422.0, "16-BIT BIT-SLICED CPU (4 × ULA-SLICE4 + 8 × 2148)");
    draw_zone(f, &lc, 40.0, 590.0, 322.0, 98.0,  "STACK COUNTERS & DECODE (4 × 74LS193 + 74LS)");
    draw_zone(f, &lc, 40.0, 698.0, 322.0, 118.0, "CONTROL ULA & PORT $C0 LATCH (ULA-CTRL + 2 × 74LS374)");

    draw_zone(f, &lc, 408.0, 102.0, 348.0, 122.0, "ALE LATCHES & 4KB FORTH ROM (3 × 74S373 + 2 × 2716)");
    draw_zone(f, &lc, 408.0, 232.0, 348.0, 294.0, "SPLIT 64KB+64KB DRAM & VRAM (64 × MK4116-2 + LS245)");
    draw_zone(f, &lc, 408.0, 534.0, 348.0, 134.0, "CRT VIDEO & CLOCK ULA (370p60 TTL / RS-170 525i)");
    draw_zone(f, &lc, 408.0, 678.0, 348.0, 138.0, "2-BIT PARCEL RING HOST ULA & 2114A FIFO (STATION 0)");

    // Central AD[15:0] (gold) and CTL[10:0] (cyan) PCB bus spines.
    fprintf(f, "  <line x1=\"385\" y1=\"132\" x2=\"385\" y2=\"786\" stroke=\"#e6b450\" stroke-width=\"4.5\" stroke-linecap=\"round\"/>\n");
    fprintf(f, "  <line x1=\"396\" y1=\"156\" x2=\"396\" y2=\"766\" stroke=\"#4ec9b0\" stroke-width=\"3.0\" stroke-linecap=\"round\"/>\n");
    fprintf(f, "  <text transform=\"translate(377,472) rotate(-90)\" text-anchor=\"middle\" fill=\"#ffe08a\" "
               "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"9.0\" font-weight=\"700\">AD[15:0] MULTIPLEXED BUS</text>\n");

    // Horizontal AD[15:0] and CTL[10:0] taps into every zone.
    double slice_ys[4] = {134.0, 226.0, 318.0, 410.0};
    for (int k = 0; k < 4; k++) {
        double mid = slice_ys[k] + 29.0;
        // Slice <-> AD[15:0] & CTL[10:0]
        fprintf(f, "  <line x1=\"218\" y1=\"%.1f\" x2=\"385\" y2=\"%.1f\" stroke=\"#e6b450\" stroke-width=\"2.0\" stroke-opacity=\"0.75\"/>\n",
                mid - 16.0, mid - 16.0);
        fprintf(f, "  <line x1=\"218\" y1=\"%.1f\" x2=\"396\" y2=\"%.1f\" stroke=\"#4ec9b0\" stroke-width=\"1.6\" stroke-opacity=\"0.75\"/>\n",
                mid + 16.0, mid + 16.0);
        // Dedicated DS[3:0] and RS[3:0] coral traces to paired 2148 SRAMs.
        fprintf(f, "  <line x1=\"218\" y1=\"%.1f\" x2=\"300\" y2=\"%.1f\" stroke=\"#e07a5f\" stroke-width=\"2.4\"/>\n",
                mid, mid);
        if (k < 3) {
            // Carry / PC-carry / 1-bit shift / zero neighbour chain between slices.
            fprintf(f, "  <line x1=\"136\" y1=\"%.1f\" x2=\"136\" y2=\"%.1f\" stroke=\"#8ee3c8\" stroke-width=\"1.8\" stroke-dasharray=\"2,2\"/>\n",
                    slice_ys[k] + 62.0, slice_ys[k + 1] - 4.0);
        }
    }
    // Bus taps to latches/ROM, Lower DRAM + 74LS245 bridge, Ring Host ULA, Stack counters, and Control ULA.
    double right_taps[3] = {175.0, 345.0, 742.0};
    for (int i = 0; i < 3; i++) {
        fprintf(f, "  <line x1=\"385\" y1=\"%.1f\" x2=\"416\" y2=\"%.1f\" stroke=\"#e6b450\" stroke-width=\"2.6\"/>\n",
                right_taps[i], right_taps[i]);
    }
    // Private VD[15:0] + VA[6:0] VRAM bus between U6 ULA-VIDEO and Upper 64KB DRAM / 74LS245 bridge.
    fprintf(f, "  <line x1=\"552\" y1=\"492\" x2=\"552\" y2=\"562\" stroke=\"#58a6ff\" stroke-width=\"3.2\" stroke-linecap=\"round\"/>\n");
    fprintf(f, "  <line x1=\"396\" y1=\"604\" x2=\"416\" y2=\"604\" stroke=\"#4ec9b0\" stroke-width=\"2.0\"/>\n");
    fprintf(f, "  <line x1=\"362\" y1=\"644\" x2=\"396\" y2=\"644\" stroke=\"#4ec9b0\" stroke-width=\"2.0\"/>\n");
    fprintf(f, "  <line x1=\"218\" y1=\"754\" x2=\"385\" y2=\"754\" stroke=\"#e6b450\" stroke-width=\"2.6\"/>\n");
    fprintf(f, "  <line x1=\"218\" y1=\"766\" x2=\"396\" y2=\"766\" stroke=\"#4ec9b0\" stroke-width=\"2.6\"/>\n");

    // 4 x ULA-SLICE4 + 8 x 2148 stack SRAMs.
    for (int k = 0; k < 4; k++) {
        char u_lbl[48], b_lbl[48], g_lbl[48], ds_lbl[24], rs_lbl[24], id[32];
        snprintf(u_lbl, sizeof(u_lbl), "U%d • ULA-SLICE4 #%d", k + 1, k);
        snprintf(b_lbl, sizeof(b_lbl), "Bits [%d:%d] • T,N,R,PC,A,B", k * 4 + 3, k * 4);
        snprintf(g_lbl, sizeof(g_lbl), "%ld gates • %ld FFs • %ldp", sl4.gates, sl4.flops, sl4.pins);
        snprintf(id, sizeof(id), "MAIN_SLICE_%d", k);
        draw_dip(f, &lc, 0, 52.0, slice_ys[k], 166.0, 58.0, 40, 1, 0, u_lbl, b_lbl, g_lbl, id);

        snprintf(ds_lbl, sizeof(ds_lbl), "DS[%d:%d]", k * 4 + 3, k * 4);
        snprintf(id, sizeof(id), "MAIN_2148_DS_%d", k);
        draw_dip(f, &lc, 0, 238.0, slice_ys[k], 52.0, 58.0, 18, 0, 0, "2148", "1K×4 70ns", ds_lbl, id);

        snprintf(rs_lbl, sizeof(rs_lbl), "RS[%d:%d]", k * 4 + 3, k * 4);
        snprintf(id, sizeof(id), "MAIN_2148_RS_%d", k);
        draw_dip(f, &lc, 0, 300.0, slice_ys[k], 52.0, 58.0, 18, 0, 0, "2148", "1K×4 70ns", rs_lbl, id);
    }
    draw_zone_note(f, &lc, 40.0, 322.0, 513.0, "4b lookahead carry, wired-AND zero & 1b shift/mul");

    // 32-bit zero-NRE expansion silkscreen footprint callout.
    fprintf(f, "  <rect x=\"40\" y=\"532\" width=\"322\" height=\"50\" rx=\"5\" fill=\"#10281d\" "
               "stroke=\"#ffd97d\" stroke-opacity=\"0.65\" stroke-dasharray=\"5,3\" stroke-width=\"1.2\"/>\n");
    fprintf(f, "  <text x=\"201\" y=\"552\" text-anchor=\"middle\" fill=\"#ffe08a\" "
               "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"9.5\" font-weight=\"700\">32-BIT EXPANSION ($0 NEW MASK NRE)</text>\n");
    fprintf(f, "  <text x=\"201\" y=\"570\" text-anchor=\"middle\" fill=\"#c8e6d4\" "
               "font-family=\"system-ui,-apple-system,Segoe UI,sans-serif\" font-size=\"9.1\">Gang 8 × ULA-SLICE4 + 16 × 2148 SRAM (20.23M QuickDraw clks)</text>\n");

    // Stack counters (4 x 74LS193 + 74LS decode).
    const char* cnt_names[4] = {"DA[3:0]", "DA[7:4]", "RA[3:0]", "RA[7:4]"};
    for (int i = 0; i < 4; i++) {
        char id[32];
        snprintf(id, sizeof(id), "MAIN_LS193_%d", i);
        draw_dip(f, &lc, 0, 50.0 + i * 58.0, 616.0, 50.0, 54.0, 16, 0, 0, "74LS193", cnt_names[i], NULL, id);
    }
    draw_dip(f, &lc, 0, 284.0, 616.0, 68.0, 54.0, 14, 0, 0, "74LS DEC", "STK WE#", NULL, "MAIN_STK_DEC");

    // Workstation Control ULA + 2 x 74LS374 ioa_reg latches.
    {
        char g_lbl[48];
        snprintf(g_lbl, sizeof(g_lbl), "%ld gates • %ld FFs • %ldp", ctl.gates, ctl.flops, ctl.pins);
        draw_dip(f, &lc, 0, 52.0, 728.0, 166.0, 62.0, 40, 1, 0,
                 "U5 • ULA-CTRL", "IR, CTL[10:0], DEV#, WE#", g_lbl, "MAIN_ULA_CTRL");
        draw_dip(f, &lc, 0, 234.0, 728.0, 54.0, 62.0, 20, 0, 0, "74LS374", "IOA LO", "Port $C0", "MAIN_IOA_LO");
        draw_dip(f, &lc, 0, 298.0, 728.0, 54.0, 62.0, 20, 0, 0, "74LS374", "IOA HI", "Port $C0", "MAIN_IOA_HI");
    }

    // Zone 2 top: 3 x 74S373 ALE latches + 2 x 2716 2KB UV-EPROMs (4KB Forth ROM).
    draw_dip(f, &lc, 0, 416.0, 134.0, 48.0, 58.0, 20, 0, 0, "74S373", "MA_LO", "G=ALE", "MAIN_373_LO");
    draw_dip(f, &lc, 0, 472.0, 134.0, 48.0, 58.0, 20, 0, 0, "74S373", "MA_HI", "G=ALE", "MAIN_373_HI");
    draw_dip(f, &lc, 0, 528.0, 134.0, 48.0, 58.0, 20, 0, 0, "74S373", "BUS", "DEV/WE", "MAIN_373_CTL");
    draw_dip(f, &lc, 0, 588.0, 134.0, 76.0, 58.0, 24, 0, 1, "2716", "ROM LO", "2KB", "MAIN_2716_LO");
    draw_dip(f, &lc, 0, 672.0, 134.0, 76.0, 58.0, 24, 0, 1, "2716", "ROM HI", "2KB", "MAIN_2716_HI");
    draw_zone_note(f, &lc, 408.0, 348.0, 216.0, "4KB ROM ($0000..$07FF): Forth, compiler, tasks & ring boot");

    // Zone 2 middle: 64 x MK4116-2 split along MA[15] into 32 Lower Fast-RAM + 32 Upper VRAM behind 2x74LS245 + 4x74LS157.
    for (int c = 0; c < 16; c++) {
        fprintf(f, "  <text x=\"%.1f\" y=\"257.0\" text-anchor=\"middle\" fill=\"#9fe0ba\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"7.0\">D%d</text>\n",
                423.5 + c * 20.6, c);
    }
    fprintf(f, "  <line x1=\"414\" y1=\"345.5\" x2=\"748\" y2=\"345.5\" stroke=\"#58a6ff\" stroke-opacity=\"0.65\" stroke-dasharray=\"4,3\" stroke-width=\"1.2\"/>\n");
    for (int r = 0; r < 4; r++) {
        double ry = 262.0 + r * 43.0;
        for (int c = 0; c < 16; c++) {
            char id[32];
            snprintf(id, sizeof(id), "MAIN_4116_B%d_D%d", r, c);
            draw_vdip16(f, &lc, 0, 416.0 + c * 20.6, ry, 15.0, 37.0, "4116", id);
        }
    }
    draw_dip(f, &lc, 0, 415.0, 442.0, 50.6, 46.0, 16, 0, 0, "2×LS157", "LO MUX",  "$0..$7F", "MAIN_LS157_LO");
    draw_dip(f, &lc, 0, 471.2, 442.0, 50.6, 46.0, 16, 0, 0, "2×LS157", "HI MUX",  "CPU/CRT", "MAIN_LS157_HI");
    draw_dip(f, &lc, 0, 527.4, 442.0, 50.6, 46.0, 20, 0, 0, "2×LS245", "AD↔VD",   "MA[15]",  "MAIN_LS245_VRAM");
    draw_dip(f, &lc, 0, 583.6, 442.0, 50.6, 46.0, 16, 0, 0, "74LS138", "2+2 BK",  "RAS0..3", "MAIN_LS138_RAS");
    draw_dip(f, &lc, 0, 639.8, 442.0, 50.6, 46.0, 16, 0, 0, "175+153", "PRECHG",  "WAIT#",   "MAIN_PRECHG_WAIT");
    draw_dip(f, &lc, 0, 696.0, 442.0, 50.6, 46.0, 20, 0, 0, "74LS244", "$E1/$E2", "key?/ms", "MAIN_LS244_MS");
    draw_zone_note(f, &lc, 408.0, 348.0, 513.0, "32 Fast ($0..$7FFF) + 32 VRAM ($8000+) MK4116-2 • 3.92 MHz");

    // Zone 3 top: ULA-VIDEO + 15.6672 / 14.31818 MHz crystal can + TTL/BNC video header.
    {
        char g_lbl[48];
        snprintf(g_lbl, sizeof(g_lbl), "%ld gates • %ld FFs • %ldp", vid.gates, vid.flops, vid.pins);
        draw_dip(f, &lc, 0, 416.0, 566.0, 166.0, 62.0, 40, 1, 0,
                 "U6 • ULA-VIDEO", "VD[15:0], LREF#, NTSC", g_lbl, "MAIN_ULA_VIDEO");

        add_box(&lc, 0, 594.0, 573.0, 92.0, 48.0, "MAIN_XTAL");
        fprintf(f, "  <rect x=\"594\" y=\"573\" width=\"92\" height=\"48\" rx=\"12\" fill=\"url(#xtalGrad)\" stroke=\"#5c6975\" stroke-width=\"1.5\"/>\n");
        fprintf(f, "  <rect x=\"599\" y=\"578\" width=\"82\" height=\"38\" rx=\"9\" fill=\"none\" stroke=\"#ffffff\" stroke-opacity=\"0.45\" stroke-width=\"0.9\"/>\n");
        fprintf(f, "  <text x=\"640\" y=\"594\" text-anchor=\"middle\" fill=\"#111820\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"9.2\" font-weight=\"700\">15.67 / 14.32</text>\n");
        fprintf(f, "  <text x=\"640\" y=\"608\" text-anchor=\"middle\" fill=\"#253240\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"8.3\" font-weight=\"600\">MHz Y1 XTAL</text>\n");

        add_box(&lc, 0, 698.0, 564.0, 50.0, 66.0, "MAIN_CRT_HDR");
        fprintf(f, "  <rect x=\"698\" y=\"564\" width=\"50\" height=\"66\" rx=\"3\" fill=\"#1d2228\" stroke=\"#d4a843\" stroke-width=\"1.3\"/>\n");
        fprintf(f, "  <text x=\"723\" y=\"588\" text-anchor=\"middle\" fill=\"#ffe08a\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"8.4\" font-weight=\"700\">CRT/BNC</text>\n");
        fprintf(f, "  <text x=\"723\" y=\"602\" text-anchor=\"middle\" fill=\"#c8d4e0\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"7.8\">TTL/75Ω</text>\n");
        fprintf(f, "  <text x=\"723\" y=\"615\" text-anchor=\"middle\" fill=\"#8ee3c8\" "
                   "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"7.6\">60p/525i</text>\n");

        draw_zone_note(f, &lc, 408.0, 348.0, 656.0, "512×342 on VD[15:0]: 60.15Hz TTL or 525i RS-170 CSYNC#");
    }

    // Zone 3 bottom: ULA-RING-HOST + 2114A Event FIFO + 74LS393/138 + 10-pin Ring IDC port.
    {
        char g_lbl[48];
        snprintf(g_lbl, sizeof(g_lbl), "%ld gates • %ld FFs • %ldp", rhost.gates, rhost.flops, rhost.pins);
        draw_dip(f, &lc, 0, 416.0, 710.0, 166.0, 62.0, 40, 1, 0,
                 "U7 • ULA-RING-HOST", "2b Ring + Console + $5F0", g_lbl, "MAIN_ULA_RING_HOST");
        draw_dip(f, &lc, 0, 590.0, 710.0, 48.0, 62.0, 18, 0, 0, "2114A", "1K×4", "EV FIFO", "MAIN_2114_EV");
        draw_dip(f, &lc, 0, 646.0, 710.0, 52.0, 62.0, 16, 0, 0, "LS393×2", "+LS138", "HCMD", "MAIN_EV_CNT");

        add_box(&lc, 0, 706.0, 708.0, 42.0, 66.0, "MAIN_RING_HDR");
        fprintf(f, "  <rect x=\"706\" y=\"708\" width=\"42\" height=\"66\" rx=\"3\" fill=\"#22272e\" stroke=\"#c586c0\" stroke-width=\"1.5\"/>\n");
        for (int p = 0; p < 5; p++) {
            double py = 718.0 + p * 11.5;
            fprintf(f, "  <circle cx=\"719\" cy=\"%.1f\" r=\"2.0\" fill=\"#d4a843\"/>\n", py);
            fprintf(f, "  <circle cx=\"735\" cy=\"%.1f\" r=\"2.0\" fill=\"#d4a843\"/>\n", py);
        }
        draw_zone_note(f, &lc, 408.0, 348.0, 802.0, "OP_ENUM switchless IDs • 20-event FIFO • 980 KB/s ring");
    }

    // =========================================== THREE IDENTICAL DAUGHTER CARDS
    draw_daughter_card(f, &lc, 0, 838.0, 68.0,  &hctl, &hdp, &hrio,
                       "00", "RS-232 UART", "DB-25", "RS-232",
                       "-> 8N1 RS-232 Serial Console (TXD, RXD, RTS credit flow)");
    draw_daughter_card(f, &lc, 1, 838.0, 334.0, &hctl, &hdp, &hrio,
                       "01", "SA850 FLOPPY", "50-PIN", "SA850",
                       "-> 19-Wire Shugart MFM Drive ($A1FE/$A1FB, 3:1 interleave)");
    draw_daughter_card(f, &lc, 2, 838.0, 600.0, &hctl, &hdp, &hrio,
                       "10", "PS/2 + MOUSE", "PS/2 +", "MOUSE",
                       "-> 11-Bit PS/2 Set-2 Keyboard & 5-Wire Gray-Code Mouse");

    // ======================== CLOSED 10-PIN 2-BIT PARCEL RING RIBBON CABLES
    // Hop 0: Main Board RING OUT (748, 726) -> up channel x=797 -> Station #1 RING IN (846, 134)
    fprintf(f, "  <path d=\"M 748 726 L 797 726 L 797 134 L 846 134\" fill=\"none\" stroke=\"#c586c0\" stroke-width=\"4.0\" stroke-linejoin=\"round\"/>\n");
    fprintf(f, "  <polygon points=\"846,134 837,129 837,139\" fill=\"#e2a8de\"/>\n");

    // Hop 1: Station #1 RING OUT (846, 174) -> x=818 -> Station #2 RING IN (846, 400)
    fprintf(f, "  <path d=\"M 846 174 L 818 174 L 818 400 L 846 400\" fill=\"none\" stroke=\"#c586c0\" stroke-width=\"4.0\" stroke-linejoin=\"round\"/>\n");
    fprintf(f, "  <polygon points=\"846,400 837,395 837,405\" fill=\"#e2a8de\"/>\n");

    // Hop 2: Station #2 RING OUT (846, 440) -> x=818 -> Station #3 RING IN (846, 666)
    fprintf(f, "  <path d=\"M 846 440 L 818 440 L 818 666 L 846 666\" fill=\"none\" stroke=\"#c586c0\" stroke-width=\"4.0\" stroke-linejoin=\"round\"/>\n");
    fprintf(f, "  <polygon points=\"846,666 837,661 837,671\" fill=\"#e2a8de\"/>\n");

    // Hop 3 (closing the ring!): Station #3 RING OUT (846, 706) -> x=818 -> y=756 -> Main Board RING IN (748, 756)
    fprintf(f, "  <path d=\"M 846 706 L 818 706 L 818 756 L 748 756\" fill=\"none\" stroke=\"#9d65c9\" stroke-width=\"4.0\" stroke-dasharray=\"7,4\" stroke-linejoin=\"round\"/>\n");
    fprintf(f, "  <polygon points=\"748,756 757,751 757,761\" fill=\"#d2a8ff\"/>\n");

    fprintf(f, "  <text transform=\"translate(787,430) rotate(-90)\" text-anchor=\"middle\" fill=\"#e2a8de\" "
               "font-family=\"ui-monospace,SFMono-Regular,Menlo,monospace\" font-size=\"9.5\" font-weight=\"700\">10-PIN 2-BIT PARCEL RING LOOP (5 OUT + 5 IN, 8 CLKS / 16b PARCEL)</text>\n");

    fprintf(f, "</svg>\n");
    if (fclose(f) != 0) {
        perror(argv[1]);
        free(lc.boxes);
        return(1);
    }

    int ok = verify_layout(&lc);
    long placed = lc.count;
    free(lc.boxes);
    if (!ok) return(1);

    printf("%s: %ld components placed with 0 overlaps (host %ld gates, 3 stations 3x%ld gates, total %ld gates)\n",
           argv[1], placed, host_gates, hctl.gates + hdp.gates + hrio.gates, total_gates);
    return(0);
}
