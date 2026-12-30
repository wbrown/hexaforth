//
// game_test IMAGE.hex DISK.img GAMES.img FORTH [SEED]
//
// Tests the game Shufflepuck Cantina (forth/shufflepuck.fs) against the
// same game played and drawn here.
//
// It is a contrastive test.  The model below has the view as divisions,
// the motion as arithmetic on whole numbers of any size, and a picture
// drawn one pixel at a time.  The machine makes its tables from one
// quotient to the next, keeps what each thing covers and puts it back,
// and draws from pictures a cell at a time.  Nothing is built from the
// model.  The game's sizes and speeds are constants in its source, and
// the test reads them from there.
//
// The machine is the nucleus on vm.c (nucleus.h), as the image a machine
// boots from a disk with, and DISK.img is that disk.  The game's source is
// typed at the prompt, because the names a file keeps for itself are gone
// once the file has been included.  Then:
//
//   the view      each number of the machine's tables of the view
//   the places    the puck at every distance, and the paddle anywhere
//                 it can be, drawn over what was drawn before
//   the game      frames of random lengths, with the pointer after the
//                 puck, still, thrust at it, cut across it, anywhere, and
//                 away from it.  After each frame the place and the speed of the three
//                 things are compared, and every pixel of the screen
//   the closing   the window closed, which must give back the game's
//                 memory and the screen, and the game opened again
//
// And on a machine of its own the game is compiled from GAMES.img, the
// disk it is on, by its title.
//
// It prints how much it compared.  It fails if anything differs, or if in
// the frames a paddle never met the puck, or never missed it.
//

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "nucleus.h"
#include "ovals.h"
#include "tables.h"

enum { FRAMES = 1200,SCREEN = 1024 * 1024 };

static const char GAME[] = "shufflepuck.fs";

// The game's constants, under the names its source gives them.
static int64_t HALF_WIDE, TABLE_LONG, EYE_BACK, EYE_UP, RADIUS, PUCK_UP, RAIL_UP;
static int64_t PADDLE_HALF, PADDLE_UP, PADDLE_EDGE, PADDLE_BACK;
static int64_t LONGEST, FASTEST, SLOWEST, RIVAL_FASTEST;

enum { PLACES = 32 };           // the places in a unit

static void constants(void) {
    static const struct { const char* name; int64_t* is; } ALL[] = {
        {"HALF-WIDE", &HALF_WIDE}, {"TABLE-LONG", &TABLE_LONG}, {"EYE-BACK", &EYE_BACK}, {"EYE-UP", &EYE_UP},
        {"RADIUS", &RADIUS}, {"PUCK-UP", &PUCK_UP}, {"RAIL-UP", &RAIL_UP}, {"PADDLE-HALF", &PADDLE_HALF},
        {"PADDLE-UP", &PADDLE_UP}, {"PADDLE-EDGE", &PADDLE_EDGE}, {"PADDLE-BACK", &PADDLE_BACK},
        {"LONGEST", &LONGEST}, {"FASTEST", &FASTEST}, {"SLOWEST", &SLOWEST}, {"RIVAL-FASTEST", &RIVAL_FASTEST}};
    for(size_t n=0; n < sizeof(ALL) / sizeof(ALL[0]); n++) *ALL[n].is = constant(GAME, ALL[n].name);
}

static int64_t least(int64_t a, int64_t b) { return(a < b ? a : b); }
static int64_t most(int64_t a, int64_t b) { return(a > b ? a : b); }
static int64_t within(int64_t x, int64_t lo, int64_t hi) { return(most(lo, least(x, hi))); }

// ---- the table as the eye sees it

static int64_t near_half(void) { return(DISP_W * 15 / 32); }
static int64_t near_row(void) { return(DISP_H * 15 / 16); }
static int64_t near_px(int64_t units) { return(units * near_half() / HALF_WIDE); }
static int64_t horizon(void) { return(near_row() - near_px(EYE_UP)); }

// Pixels at the near end, as they are seen z units along the table.
static int64_t shrunk(int64_t n, int64_t z) { return(n * EYE_BACK / (EYE_BACK + z)); }
static int64_t half_at(int64_t z) { return(shrunk(near_half(), z)); }
static int64_t row_at(int64_t z) { return(horizon() + shrunk(near_px(EYE_UP), z)); }
static int64_t half_row(void) { return(row_at(TABLE_LONG / 2)); }

// Units at z in pixels, and a place across the table as a column.
static int64_t seen(int64_t units, int64_t z) { return(units * half_at(z) / HALF_WIDE); }
static int64_t across(int64_t x, int64_t z) { return(DISP_W / 2 - half_at(z) + x * half_at(z) / (HALF_WIDE * PLACES)); }

// The place along the table that a row of the screen shows.
static int64_t aim_of(int64_t row) {
    return(EYE_BACK * PLACES * (near_row() - horizon()) / (row - horizon()) - EYE_BACK * PLACES);
}

// Half the table's width at a row, and that with its rails.
static int64_t row_half(int64_t row) { return(near_half() * (row - horizon()) / (near_row() - horizon())); }
static int64_t railed(int64_t half) { return(half + half / 32); }

// ---- the picture, one byte to a pixel, 1 for black

static uint8_t table_is[SCREEN], drawn[SCREEN];

static void pixel(uint8_t* on, int64_t x, int64_t y, bool black) {
    if (x >= 0 && x < DISP_W && y >= 0 && y < DISP_H) on[y * DISP_W + x] = black;
}

static void filled(uint8_t* on, int64_t x, int64_t y, int64_t w, int64_t h, bool black) {
    for(int64_t down=0; down < h; down++) for(int64_t right=0; right < w; right++) pixel(on, x + right, y + down, black);
}

static void centred(uint8_t* on, int64_t y, int64_t h, int64_t half, bool black) {
    filled(on, DISP_W / 2 - half, y, 2 * half, h, black);
}

static void table_drawn(void) {
    const pattern gray = pattern_named("display.fs", "p-gray");
    for(int y=0; y < DISP_H; y++) for(int x=0; x < DISP_W; x++) pixel(table_is, x, y, pattern_pixel(&gray, x, y));
    const int64_t far_row = row_at(TABLE_LONG - 1);
    for(int64_t y=far_row; y < near_row(); y++) {
        centred(table_is, y, 1, railed(row_half(y)), true);
        centred(table_is, y, 1, row_half(y), false);
    }
    const int64_t far_up = shrunk(near_px(RAIL_UP), TABLE_LONG - 1);
    centred(table_is, far_row - far_up, far_up, railed(row_half(far_row)), true);
    centred(table_is, near_row(), near_px(RAIL_UP), railed(near_half()), true);
    centred(table_is, half_row(), 1, half_at(TABLE_LONG / 2), true);
}

// True if the pixel x across and y down from an oval's middle is in it
// (ovals.h).  The oval is rx pixels to each side and ry up and down, its
// middle row and column besides.
static bool about(int64_t x, int64_t y, int64_t rx, int64_t ry) {
    return(in_oval(x + rx, y + ry, 2 * rx + 1, 2 * ry + 1));
}

static int64_t puck_half(int64_t z) { return((half_at(z) * RADIUS + HALF_WIDE / 2) / HALF_WIDE); }

// The puck is an oval, and the same oval as many rows lower as its side is
// high, with all between them black, and a white oval inside the upper one.
static void puck_drawn(int64_t x, int64_t place) {
    const int64_t z = place / PLACES, rx = puck_half(z);
    const int64_t ry = (2 * rx * rx * EYE_UP / (puck_half(0) * EYE_BACK) + 1) / 2;
    const int64_t side = rx * PUCK_UP / RADIUS;
    const int64_t mid = across(x, z), top = row_at(z) - side;       // the upper oval's middle row
    for(int64_t down=-ry; down <= ry + side; down++) {
        for(int64_t right=-rx; right <= rx; right++) {
            const int64_t nearest = down < 0 ? down : down > side ? down - side : 0;
            if (!about(right, nearest, rx, ry)) continue;
            pixel(drawn, mid + right, top + down, !about(right, down, rx - 2, most(ry - 1, 0)));
        }
    }
}

static void pane_drawn(int64_t x, int64_t place, bool white) {
    const int64_t z = place / PLACES, half = seen(PADDLE_HALF, z), high = seen(PADDLE_UP, z);
    const int64_t edge = most(seen(PADDLE_EDGE, z), 1), left = across(x, z) - half, top = row_at(z) + 1 - high;
    const int64_t wide = 2 * half + 1;
    for(int64_t down=0; down < high; down++) {
        for(int64_t right=0; right < wide; right++) {
            const bool on_edge = down < edge || down >= high - edge || right < edge || right >= wide - edge;
            if (on_edge || white) pixel(drawn, left + right, top + down, on_edge);
        }
    }
}

// ---- the game

typedef struct { int64_t x, vx, z, vz; } thing;
static thing puck, paddle, rival;

static void all_drawn(void) {
    memcpy(drawn, table_is, sizeof(drawn));
    const int64_t z = puck.z / PLACES;
    const bool past_rival = z > rival.z / PLACES, past_player = z > paddle.z / PLACES;
    if (past_rival) puck_drawn(puck.x, puck.z);
    pane_drawn(rival.x, rival.z, true);
    if (!past_rival && past_player) puck_drawn(puck.x, puck.z);
    pane_drawn(paddle.x, paddle.z, false);
    if (!past_player) puck_drawn(puck.x, puck.z);
}

static long met_paddle, met_rival, missed_paddle, missed_rival, met_rail;

// A place and a speed after some milliseconds, between two rails.  C
// divides towards zero, as the game does.
static void slid(int64_t* at, int64_t* speed, int64_t ms, int64_t units) {
    const int64_t lo = RADIUS * PLACES, hi = (units - RADIUS) * PLACES;
    *at += *speed * ms / 16;
    if (*at > hi) *at = 2 * hi - *at, *speed = -llabs(*speed), met_rail++;
    else if (*at < lo) *at = 2 * lo - *at, *speed = llabs(*speed), met_rail++;
}

static int64_t on_table(int64_t x) {
    return(within(x, PADDLE_HALF * PLACES, (2 * HALF_WIDE - PADDLE_HALF) * PLACES));
}

// A paddle's place, and the speed it takes from having gone there.
static void went(int64_t* at, int64_t* speed, int64_t to, int64_t ms) {
    const int64_t far = ms * FASTEST / 16, d = within(to - *at, -far, far);
    *speed = d * (1024 / ms) / 64;
    *at = to;
}

// Where the paddle stands for a pointer at a column and a row.
static thing aimed(int64_t column, int64_t row) {
    thing to = { 0 };
    to.z = most(aim_of(within(row, half_row(), near_row())), PADDLE_BACK * PLACES);
    const int64_t half = half_at(to.z / PLACES);
    to.x = on_table((within(column - DISP_W / 2, -half, half) + half) * 4096 / half);
    return(to);
}

// The puck, which was dx and dz from a paddle a frame ago, turns if it has
// come to it since.  Returns true if it came as far as the paddle.
static bool turned(int64_t dx, int64_t dz, const thing* pad, long* met, long* missed) {
    const int64_t side = dz < 0 ? -1 : 1, reach = RADIUS * PLACES;
    const int64_t was = dz * side - reach, is = (puck.z - pad->z) * side - reach;
    if (was < 0 || is >= 0) return(false);
    const int64_t at = dx + (puck.x - pad->x - dx) * was / (was - is);
    if (llabs(at) > (PADDLE_HALF + RADIUS) * PLACES) {      // a puck that touches the paddle's edge has met it
        (*missed)++;
        return(true);
    }
    (*met)++;
    puck.vz = within((2 * pad->vz - puck.vz) * side, SLOWEST, FASTEST) * side;
    puck.vx = within(puck.vx + pad->vx / 4, -FASTEST, FASTEST);
    puck.z = pad->z + side * reach;
    return(true);
}

static void stepped(int64_t ms, int64_t column, int64_t row) {
    ms = least(ms, LONGEST);
    const int64_t rx = puck.x - rival.x, rz = puck.z - rival.z, px = puck.x - paddle.x, pz = puck.z - paddle.z;
    slid(&puck.x, &puck.vx, ms, 2 * HALF_WIDE);
    slid(&puck.z, &puck.vz, ms, TABLE_LONG);
    const int64_t far = ms * RIVAL_FASTEST / 16;
    went(&rival.x, &rival.vx, on_table(rival.x + within(puck.x - rival.x, -far, far)), ms);
    const thing to = aimed(column, row);
    went(&paddle.x, &paddle.vx, to.x, ms);
    went(&paddle.z, &paddle.vz, to.z, ms);
    turned(px, pz, &paddle, &met_paddle, &missed_paddle);
    if (rz < 0) turned(rx, rz, &rival, &met_rival, &missed_rival);
}

// ---- the machine

static uint64_t puck_at, paddle_at, rival_at;       // the addresses of the three
static long frames, places, numbers;
static long long pixels;

static int64_t signed_at(uint64_t addr) {
    const int spare = 64 - CELL_BITS;
    return((int64_t)(fetch(addr) << spare) >> spare);
}

// Prints the three things as the machine has them and as the model does:
// each a place across and its speed, and a place along and its speed.
static void things_said(void) {
    const struct { const char* name; uint64_t at; const thing* is; } ALL[] = {
        {"puck", puck_at, &puck}, {"paddle", paddle_at, &paddle}, {"rival", rival_at, &rival}};
    for(int k=0; k < 3; k++) {
        printf("%-6s is", ALL[k].name);
        for(int c=0; c < 4; c++) printf(" %" PRId64, signed_at(ALL[k].at + c));
        printf(", and is to be %" PRId64 " %" PRId64 " %" PRId64 " %" PRId64 "\n",
               ALL[k].is->x, ALL[k].is->vx, ALL[k].is->z, ALL[k].is->vz);
    }
}

static void fail(const char* doing, long n) {
    if (puck_at) things_said();
    printf("FAIL the game, cells of %d bits: %s %ld.  The machine said:\n%s\n", CELL_BITS, doing, n, said);
    exit(EXIT_FAILURE);
}

// Types the queued lines, which must leave `count` cells and no error.
static void typed(const char* doing, long n, int count) {
    type_more();
    if (strstr(said, "error:") || machine.SP != count) fail(doing, n);
}

static void thing_same(const char* what, uint64_t at, const thing* is, const char* doing, long n) {
    const int64_t wanted[] = { is->x, is->vx, is->z, is->vz };
    static const char* const CALLED[] = { "place across", "speed across", "place along", "speed along" };
    for(int k=0; k < 4; k++) {
        const int64_t has = signed_at(at + k);
        if (has == wanted[k]) continue;
        printf("the %s's %s is %" PRId64 ", and is to be %" PRId64 "\n", what, CALLED[k], has, wanted[k]);
        fail(doing, n);
    }
}

static void screen_same(const char* doing, long n) {
    long differ = 0, x0 = 0, y0 = 0;
    for(int y=0; y < DISP_H; y++) {
        for(int x=0; x < DISP_W; x++) {
            if (black_at(x, y) == drawn[y * DISP_W + x]) continue;
            if (!differ++) x0 = x, y0 = y;
        }
    }
    pixels += DISP_W * DISP_H;
    if (!differ) return;
    printf("%ld pixels differ, the first at %ld %ld; the puck is at %" PRId64 " %" PRId64 ", the paddle at %" PRId64
           " %" PRId64 "\n", differ, x0, y0, puck.x, puck.z, paddle.x, paddle.z);
    fail(doing, n);
}

static void all_same(const char* doing, long n) {
    thing_same("puck", puck_at, &puck, doing, n);
    thing_same("paddle", paddle_at, &paddle, doing, n);
    thing_same("rival", rival_at, &rival, doing, n);
    all_drawn();
    screen_same(doing, n);
}

static void thing_put(uint64_t at, const thing* is) {
    const int64_t cells[] = { is->x, is->vx, is->z, is->vz };
    for(int k=0; k < 4; k++) store(at + k, (uint64_t)cells[k]);
}

// The whole of a file, with a zero after it, as allocated memory.
static char* bytes_of(const char* path, size_t* len) {
    FILE* in = fopen(path, "rb");
    if (!in) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    fseek(in, 0, SEEK_END);
    *len = (size_t)ftell(in);
    rewind(in);
    char* bytes = calloc(*len + 1, 1);
    if (!bytes || fread(bytes, 1, *len, in) != *len) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    fclose(in);
    return(bytes);
}

// Gives the machine a disk: a copy in a temporary file, since a file that
// is compiled from a disk leaves its names on the first one.
static void disk_is(int drive, const char* path) {
    size_t len;
    char* bytes = bytes_of(path, &len);
    FILE* disk = tmpfile();
    if (!disk || fwrite(bytes, 1, len, disk) != len) {
        perror("a copy of a disk");
        exit(EXIT_FAILURE);
    }
    free(bytes);
    machine.DISKS[drive] = disk;
    machine.DISKBLOCKS[drive] = (long)(len / DISK_BLOCK);
}

// Opens the game's window.  The console is the serial line alone, as on
// the desktop: the prompt would otherwise be drawn on the screen as well.
static void opened(const char* title) {
    line("' uart-emit dup 'emit ! 'console !");
    line("display-init wm-regions no-windows");
    line("create game-title ,\" %s\"", title);
    line("game-title rally-open launched  0 rally-draw");
    line("puck paddle rival");
    typed("opening the game", 0, 3);
    rival_at = left(0), paddle_at = left(1), puck_at = left(2);
}

// The puck as it is served, the rival in the middle, and the paddle where
// the pointer is, all as the game starts.
static void served(int64_t column, int64_t row) {
    puck = (thing){ HALF_WIDE * PLACES, signed_at(puck_at + 1), TABLE_LONG * PLACES / 2, signed_at(puck_at + 3) };
    rival = (thing){ HALF_WIDE * PLACES, 0, (TABLE_LONG - PADDLE_BACK) * PLACES, 0 };
    paddle = aimed(column, row);
}

// A table of the machine's, whose address a cell holds.
static void numbers_same(const char* name, int64_t from, int64_t to, int64_t (*is)(int64_t)) {
    line("%s @", name);
    typed(name, 0, 1);
    const uint64_t at = left(0);
    for(int64_t n=from; n < to; n++, numbers++) {
        const int64_t has = signed_at(at + (uint64_t)(n - from));
        if (has == is(n)) continue;
        printf("%s has %" PRId64 " for %" PRId64 ", and is to have %" PRId64 "\n", name, has, n, is(n));
        fail(name, (long)n);
    }
}

// Sends the pointer to a pixel, as a device says where it is: each axis in
// 32,768ths of the screen.
static void pointed(int64_t x, int64_t y) {
    line("3 0 %d on-event  3 1 %d on-event", (int)((x * 32768 + DISP_W - 1) / DISP_W),
         (int)((y * 32768 + DISP_H - 1) / DISP_H));
}

static int64_t any(int64_t lo, int64_t hi) { return(lo + random() % (hi - lo + 1)); }

int main(int argc, char *argv[]) {
    if (argc != 5 && argc != 6) {
        fprintf(stderr, "Usage: %s IMAGE.hex DISK.img GAMES.img FORTH [SEED]\n", argv[0]);
        return(1);
    }
    alarm(600);                 // kill the test if the machine never stops
    const int seed = argc == 6 ? atoi(argv[5]) : 1;
    srandom((unsigned)seed);
    nucleus_is(argv[1]);
    tables_are(argv[4]);
    constants();
    if (DISP_W * DISP_H > SCREEN) fail("there is no room for a screen of so many pixels:", DISP_W * DISP_H);
    table_drawn();

    // The game's source, and its title from its last line: app" TITLE" WORD.
    char path[strlen(argv[4]) + sizeof(GAME) + 1];
    sprintf(path, "%s/%s", argv[4], GAME);
    size_t len;
    char* source = bytes_of(path, &len);
    char title[32] = "";
    const char* last = strstr(source, "\napp\" ");
    if (!last || sscanf(last, "\napp\" %31[^\"]", title) != 1) fail("the source has no title", 0);

    start();
    disk_is(0, argv[2]);
    line("find-disks require desk.fs");
    line("%s", source);
    type();
    if (strstr(said, "error:") || machine.SP) fail("the source, typed", 0);

    opened(title);
    numbers_same("halves", 0, TABLE_LONG, half_at);
    numbers_same("rows", 0, TABLE_LONG, row_at);
    numbers_same("aims", half_row(), near_row() + 1, aim_of);

    // The places.
    served(0, 0);
    puck.vx = puck.vz = 0;
    for(int64_t z=RADIUS; z <= TABLE_LONG - RADIUS; z++, places++) {
        static const int64_t ENDS = 8;                      // one in so many is at a rail
        const int64_t lo = RADIUS * PLACES, hi = (2 * HALF_WIDE - RADIUS) * PLACES;
        puck.x = z % ENDS == 0 ? lo : z % ENDS == 1 ? hi : any(lo, hi);
        puck.z = least(z * PLACES + any(0, PLACES - 1), (TABLE_LONG - RADIUS) * PLACES);
        paddle = aimed(any(0, DISP_W - 1), any(half_row(), near_row()));
        rival.x = on_table(any(0, 2 * HALF_WIDE * PLACES));
        // what is drawn is put back before the things move
        line("all-off");
        typed("taking the things off, place", (long)z, 0);
        memcpy(drawn, table_is, sizeof(drawn));
        screen_same("the table with nothing on it, place", (long)z);
        thing_put(puck_at, &puck), thing_put(paddle_at, &paddle), thing_put(rival_at, &rival);
        line("all-on");
        typed("drawing the things, place", (long)z, 0);
        all_same("the things drawn, place", (long)z);
    }

    // The game.
    int64_t column = DISP_W / 2, row = near_row() - 20;
    pointed(column, row);
    line("all-off puck-served paddle-placed rival-placed all-on");
    typed("the serve", 0, 0);
    served(column, row);
    all_same("the serve", 0);
    enum { CHASING, STILL, THRUST, CUT, ANYWHERE, AWAY, WAYS, TURN = 25 };
    for(; frames < FRAMES; frames++) {
        const int64_t on = across(puck.x, paddle.z / PLACES), step = frames % TURN;
        switch (frames / TURN % WAYS) {
            case CHASING:  column = on + any(-20, 20), row = near_row() - any(0, 30); break;
            case STILL:    break;
            case THRUST:   column = on, row = near_row() - step % 5 * (near_row() - half_row()) / 5; break;
            case CUT:      column = on + (step % 4 - 2) * DISP_W / 16, row = near_row() - 10; break;
            case ANYWHERE: column = any(0, DISP_W - 1), row = any(0, DISP_H - 1); break;
            default:       column = DISP_W - on, row = near_row() - any(0, 10); break;
        }
        column = within(column, 0, DISP_W - 8);         // the farthest the desktop lets the pointer go
        row = within(row, 0, DISP_H - 12);
        const int64_t ms = any(16, 60);
        pointed(column, row);
        line("%d frame", (int)ms);
        typed("frame", frames, 0);
        stepped(ms, column, row);
        all_same("frame", frames);
    }

    // A repaint of the bar alone clips rally-draw to the bar, and must not
    // leave what was drawn on the table in the background kept under it.
    line("status-box inval-rect refresh");
    typed("partial refresh", 0, 0);
    all_same("partial refresh", 0);
    line("20 frame");
    typed("frame after partial refresh", 0, 0);
    stepped(20, column, row);
    all_same("frame after partial refresh", 0);
    line("all-off");
    typed("table after partial refresh", 0, 0);
    memcpy(drawn, table_is, sizeof(drawn));
    screen_same("table after partial refresh", 0);
    line("all-on");
    typed("things back after partial refresh", 0, 0);

    // The closing: the memory it had from is free from its first cell on.
    line("rally-room @  nwin @ 1- close-at  himem @  rally-room @  'whole @");
    typed("closing the game", 0, 4);
    if (left(3) != left(2) || left(1) || left(0)) fail("the game's memory or the screen, kept after closing", 0);
    opened(title);
    served(column, row);
    all_same("opened again", 0);

    // The game from its disk.
    start();
    disk_is(0, argv[2]);
    disk_is(1, argv[3]);
    line("find-disks require desk.fs");
    line("create game-title ,\" %s\"  game-title include-named  apps @ 1+ @", title);
    type();
    if (strstr(said, "error:") || machine.SP != 1 || !left(0)) fail("the game from its disk", 0);

    printf("the paddle met the puck %ld times and missed it %ld, the rival met it %ld and missed it %ld, and it met a rail %ld\n",
           met_paddle, missed_paddle, met_rival, missed_rival, met_rail);
    if (!met_paddle || !missed_paddle || !met_rival || !missed_rival || !met_rail) fail("one of those never happened in frames", frames);
    printf("ok   the game, cells of %d bits, seed %d: %ld numbers of the view, %ld places, %ld frames, %lld pixels\n",
           CELL_BITS, seed, numbers, places, frames, pixels);
    free(source);
    return(0);
}
