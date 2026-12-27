//
// The desktop's machine under QEMU.  qemu.h describes it.
//

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../vm_constants.h"
#include "../test/deskcheck.h"
#include "../util/room.h"
#include "qemu.h"

#define W       DISP_W
#define H       DISP_H
// The waiting times below are choices, not properties of the machine.
// They are in milliseconds.
#define TURN    150             // the time one turn is given
#define STARTS  10000           // the longest wait for QEMU to start
#define BOOTS   120000          // the longest wait for the desktop to come up
#define TAKES   60000           // the longest wait for the machine to handle an event
#define STEP    50              // the interval between checks while waiting

// NAMED gives QEMU's name for each key whose name is not its character.
// SHIFTED lists the characters that are typed with Shift held, and
// UNSHIFTED has the key for each of them at the same position.
static const struct { char c; const char* key; } NAMED[] = {
    {' ', "spc"}, {'\r', "ret"}, {'.', "dot"}, {',', "comma"}, {'/', "slash"}, {'-', "minus"}, {'=', "equal"},
    {';', "semicolon"}, {'\'', "apostrophe"}, {'[', "bracket_left"}, {']', "bracket_right"},
    {'\\', "backslash"}, {'`', "grave_accent"}, {0}};
static const char SHIFTED[] = "!@#$%^&*()_+:\"<>?{}|~";
static const char UNSHIFTED[] = "1234567890-=;',./[]\\`";

int qemu_scale = 1, qemu_shots, qemu_inexact;
int qemu_boot_said, qemu_boot_shown;

static pid_t qemu;              // QEMU's process
static int serial;              // the pipe that QEMU's console output is read from
static int qmp;                 // the socket that QMP commands are sent on
static char tmp[] = "/tmp/hexaforth-qemu-XXXXXX";       // a directory for QEMU's socket and for the files it dumps
static const char* disk;        // the path of the copy of the disk that QEMU was given
static uint8_t* screen;         // the last screen read: one byte per pixel, 1 for black

// Waits for a number of milliseconds.
static void wait_ms(int ms) {
    struct timespec t = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&t, NULL);
}

// Kills QEMU.  It is registered to run when the program exits.
static void stop(void) {
    if (qemu > 0) kill(qemu, SIGKILL);
}

// Prints what failed, with the system's error text, and exits.
static void fail(const char* what) {
    fprintf(stderr, "QEMU: %s: %s\n", what, strerror(errno));
    exit(EXIT_FAILURE);
}

// Returns text formatted as printf formats it, of any length.  The text is
// allocated, and the caller frees it.
static char* text_of(const char* format, va_list args) {
    va_list again;
    va_copy(again, args);
    int len = vsnprintf(NULL, 0, format, args);
    char* text = room_for((size_t)len + 2, 1);          // one byte more, so that the caller can add a newline
    vsnprintf(text, (size_t)len + 1, format, again);
    va_end(again);
    return(text);
}

// The same, with its arguments given as printf's are.
static char* text(const char* format, ...) {
    va_list args;
    va_start(args, format);
    char* is = text_of(format, args);
    va_end(args);
    return(is);
}

// Reads one line of QEMU's answer from the QMP socket, of any length.  The
// line is valid until the next call.
static const char* answer(void) {
    static char* line;
    static long room;
    long n = 0;
    for(;;) {
        char c;
        if (read(qmp, &c, 1) != 1) fail("it stopped answering");
        if (c == '\n') break;
        ONE_MORE(line, n + 1, room);
        line[n++] = c;
    }
    ONE_MORE(line, n, room);
    line[n] = '\0';
    return(line);
}

// Sends QEMU a QMP command, waits until QEMU answers with a result or an
// error, and returns that answer.  It is valid until the next command.
static const char* command(const char* format, ...) {
    va_list args;
    va_start(args, format);
    char* told = text_of(format, args);
    va_end(args);
    size_t len = strlen(told);
    told[len++] = '\n';
    if (write(qmp, told, len) != (ssize_t)len) fail("it cannot be told");
    free(told);
    const char* said = answer();
    while(!strstr(said, "\"return\"") && !strstr(said, "\"error\"")) said = answer();
    return(said);
}

// A machine that goes by reads (qemu_start) has the blkdebug driver under
// its first disk, which holds a read at a breakpoint until the breakpoint
// is removed.  A breakpoint holds one read, the first after it is set, and
// a read that meets two waits for both.  So if the next is set before the
// last is removed, the machine gets no further than one read.
static bool by_reads;           // true while the machine goes by reads
static int read_held;           // the breakpoint the next read is held at, or is held at now

// Sets or removes a breakpoint of the first disk.
static void breakpoint(const char* what, int n) {
    const char* said = command("{\"execute\": \"human-monitor-command\", \"arguments\": "
                               "{\"command-line\": \"qemu-io hd0 \\\"%s read%d\\\"\"}}", what, n);
    if (strstr(said, "\"return\": \"\"")) return;
    fprintf(stderr, "QEMU: it cannot hold a read of its disk: %s\n", said);
    exit(EXIT_FAILURE);
}
static void hold_read(int n) { breakpoint("break read_aio", n); }
static void let_read(int n) { breakpoint("remove_break", n); }

// Copies a disk into a directory and returns the copy's path.  QEMU is
// given the copy, because the machine writes to its disk and the disk the
// build made must stay unchanged.
static const char* copy_of(const char* from, const char* in) {
    unsigned char* bytes;
    size_t len = file_bytes(from, &bytes);
    if (len < DISK_BLOCK) {
        fprintf(stderr, "QEMU: %s is not a disk: it is %zu bytes\n", from, len);
        exit(EXIT_FAILURE);
    }
    char* to = text("%s/disk.img", in);
    FILE* out = fopen(to, "wb");
    if (out == NULL || fwrite(bytes, 1, len, out) != len || fclose(out)) fail(to);
    free(bytes);
    return(to);
}

void qemu_start(char* const* with, const char* elf, const char* on, const char* pictures, const char* out, bool reads) {
    disk = copy_of(on, out);
    by_reads = reads;
    if (getenv("SCALE") && atoi(getenv("SCALE")) > 1) qemu_scale = atoi(getenv("SCALE"));
    int rate = getenv("DISK") ? (int)(atof(getenv("DISK")) * 1024) : 0;
    screen = malloc((size_t)W * H);

    if (!mkdtemp(tmp)) fail(tmp);
    char* sock = text("%s/qmp", tmp);
    char* qmp_is = text("unix:%s,server,nowait", sock);
    char* from = reads
        ? text("file.driver=blkdebug,file.image.driver=file,file.image.filename=%s", disk)
        : text("file=%s", disk);
    char* drive = rate          // QEMU throttles the drive to that rate, as it does for the target `demo`
        ? text("%s,if=none,format=raw,id=hd0,throttling.bps-read=%d,throttling.bps-write=%d", from, rate, rate)
        : text("%s,if=none,format=raw,id=hd0", from);
    char* second = rate
        ? text("file=%s,if=none,format=raw,id=hd1,readonly=on,throttling.bps-read=%d", pictures, rate)
        : text("file=%s,if=none,format=raw,id=hd1,readonly=on", pictures);

    // A machine that halts turns its power off.  With -no-shutdown QEMU then
    // stops the machine and stays, so its screen and its memory can still be
    // read.  With -S the machine waits to be told to run.
    char* const devices[] = {
        "-m", "256", "-no-shutdown", "-S", "-display", "none", "-serial", "stdio", "-qmp", qmp_is, "-device", "ramfb",
        "-global", "virtio-mmio.force-legacy=false",
        "-drive", drive, "-device", "virtio-blk-device,drive=hd0,bus=virtio-mmio-bus.0",
        "-drive", second, "-device", "virtio-blk-device,drive=hd1,bus=virtio-mmio-bus.1",
        "-device", "virtio-keyboard-device", "-device", "virtio-tablet-device", "-kernel", (char*)elf, NULL };
    int first = 0;
    while (with[first]) first++;
    char* told[first + sizeof(devices) / sizeof(devices[0])];
    memcpy(told, with, first * sizeof(told[0]));
    memcpy(told + first, devices, sizeof(devices));

    int said[2];
    if (pipe(said)) fail("a pipe");
    qemu = fork();
    if (qemu < 0) fail("fork");
    if (!qemu) {
        dup2(said[1], 1);
        close(said[0]);
        int nothing = open("/dev/null", O_RDWR);
        dup2(nothing, 0);
        dup2(nothing, 2);
        execvp(told[0], told);
        _exit(127);
    }
    atexit(stop);
    close(said[1]);
    serial = said[0];
    fcntl(serial, F_SETFL, fcntl(serial, F_GETFL) | O_NONBLOCK);

    struct sockaddr_un at = { .sun_family = AF_UNIX };
    if (strlen(sock) >= sizeof(at.sun_path)) {          // sun_path is the longest name the system allows a socket
        fprintf(stderr, "QEMU: %s is too long a name for a socket\n", sock);
        exit(EXIT_FAILURE);
    }
    strcpy(at.sun_path, sock);
    qmp = socket(AF_UNIX, SOCK_STREAM, 0);
    for(int waited=0; connect(qmp, (struct sockaddr*)&at, sizeof(at)); waited += STEP) {
        if (waited > STARTS || waitpid(qemu, NULL, WNOHANG) == qemu) fail("it did not start");
        wait_ms(STEP);
    }
    answer();                                           // read QMP's greeting
    command("{\"execute\": \"qmp_capabilities\"}");
    if (by_reads) hold_read(read_held);
    command("{\"execute\": \"cont\"}");
    free(sock);
    free(qmp_is);
    free(from);
    free(drive);
    free(second);
}

const char* qemu_said(void) {
    static char* said;
    static long have, room;
    for(;;) {
        AS_MANY(said, have + BUFSIZ + 1, room);
        ssize_t got = read(serial, said + have, BUFSIZ);
        if (got <= 0) break;                            // no more output is available yet
        have += got;
    }
    said[have] = '\0';
    return(said);
}

void qemu_memory(uint64_t address, uint64_t bytes, const char* to) {
    command("{\"execute\": \"pmemsave\", \"arguments\": {\"val\": %llu, \"size\": %llu, \"filename\": \"%s\"}}",
            (unsigned long long)address, (unsigned long long)bytes, to);
}

uint64_t qemu_cell(uint64_t address) {
    char* path = text("%s/cell", tmp);
    uint64_t cell = 0;
    command("{\"execute\": \"pmemsave\", \"arguments\": {\"val\": %llu, \"size\": %d, \"filename\": \"%s\"}}",
            (unsigned long long)address, (int)sizeof(cell), path);
    FILE* in = fopen(path, "rb");
    if (in == NULL || fread(&cell, sizeof(cell), 1, in) != 1) fail(path);
    fclose(in);
    free(path);
    return(cell);
}

// The queue of each input device: how many buffers it has, and where in the
// guest's memory its two rings are.  The second 16 bits of a ring count
// the buffers put in it.  The device puts a buffer in the used ring for
// each event, and the machine puts it back in the available ring when it
// has handled the event (forth/virtio-input.fs, idev-give).
static struct { unsigned buffers; uint64_t available, used; } inputs[4];
static int ninputs;

// Returns the number after a name in an answer of QEMU's.
static uint64_t number_of(const char* said, const char* name) {
    const char* at = strstr(said, name);
    if (at == NULL || (at = strchr(at, ':')) == NULL) {
        fprintf(stderr, "QEMU: it did not say %s: %s\n", name, said);
        exit(EXIT_FAILURE);
    }
    return(strtoull(at + 1, NULL, 10));
}

// Asks QEMU for its input devices and their queues.
static void inputs_find(void) {
    static const char PATH[] = "\"path\": \"";
    char* devices = text("%s", command("{\"execute\": \"x-query-virtio\"}"));
    for(char* at = devices; (at = strstr(at, PATH)) != NULL;) {
        at += strlen(PATH);
        int len = (int)strcspn(at, "\"");
        const char* said = command("{\"execute\": \"x-query-virtio-queue-status\", "
                                   "\"arguments\": {\"path\": \"%.*s\", \"queue\": 0}}", len, at);
        if (!strstr(said, "\"virtio-input\"")) continue;
        if (ninputs == sizeof(inputs) / sizeof(inputs[0])) break;
        inputs[ninputs].buffers = (unsigned)number_of(said, "\"vring-num\"");
        inputs[ninputs].available = number_of(said, "\"vring-avail\"");
        inputs[ninputs].used = number_of(said, "\"vring-used\"");
        ninputs++;
    }
    free(devices);
    if (!ninputs) {
        fprintf(stderr, "QEMU: it has no input device\n");
        exit(EXIT_FAILURE);
    }
}

// Waits until the machine has handled every event it was sent, which is
// when every buffer of every input device is available again.
static void taken(void) {
    if (!ninputs) inputs_find();
    for(int n=0, waited=0; n < ninputs;) {
        uint16_t available = (uint16_t)(qemu_cell(inputs[n].available) >> 16);
        uint16_t used = (uint16_t)(qemu_cell(inputs[n].used) >> 16);
        if ((uint16_t)(available - used) == inputs[n].buffers) {
            n++;
            continue;
        }
        if (waited++ > TAKES) {
            fprintf(stderr, "QEMU: the machine has stopped taking events%s%s\n",
                    desk_checking ? ", during the check: " : "", desk_checking ? desk_checking : "");
            exit(EXIT_FAILURE);
        }
        wait_ms(1);
    }
}

// Sends input events to the machine through QMP.
static void events(const char* format, va_list args) {
    char* said = text_of(format, args);
    command("{\"execute\": \"input-send-event\", \"arguments\": {\"events\": [%s]}}", said);
    free(said);
}

// The same, and then waits until the machine has handled them.
static void event(const char* format, ...) {
    va_list args;
    va_start(args, format);
    events(format, args);
    va_end(args);
    taken();
}

// The same, without waiting.
static void event_now(const char* format, ...) {
    va_list args;
    va_start(args, format);
    events(format, args);
    va_end(args);
}

// Presses or releases the key that QEMU calls `name`.
static void key(const char* name, bool down) {
    event("{\"type\": \"key\", \"data\": {\"down\": %s, \"key\": {\"type\": \"qcode\", \"data\": \"%s\"}}}",
          down ? "true" : "false", name);
}

// Returns QEMU's name for the key a character is on, and sets `*shift` to
// whether Shift must be held.  The name is valid until the next call.
static const char* key_of(char c, bool* shift) {
    static char name[2];
    const char* at = c ? strchr(SHIFTED, c) : NULL;
    *shift = at != NULL || (c >= 'A' && c <= 'Z');
    if (at) c = UNSHIFTED[at - SHIFTED];
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    for(int n=0; NAMED[n].c; n++) {
        if (NAMED[n].c == c) return(NAMED[n].key);
    }
    name[0] = c;
    return(name);
}

// ---- the machine that test/deskcheck.h declares

const uint8_t* desk_screen(void);

// Returns true if the screen has text on it: some pixels that are black,
// and some that are not.  A screen that nothing has been copied to yet is
// all black, and a screen that has only been cleared is all white.
static bool text_on_screen(void) {
    const uint8_t* is = desk_screen();
    long black = 0;
    for(long at=0; at < (long)W * H; at++) black += is[at];
    return(black && black < (long)W * H);
}

// Watches a machine that compiles its system from its disk.  It prints
// each file as it starts it (files.fs, include): the file's label, a
// space, and its number of blocks.  Once the console has printed a file,
// the screen is checked for text at each read of the disk, until it has
// some or the desktop is up.  The next read is held while the screen is
// checked, so the boot goes no further.  Then the machine runs freely.
static void boot_watched(void) {
    const char* said = qemu_said();
    for(int waited=0; !qemu_boot_shown && !strstr(said, "desktop") && waited < BOOTS; waited++) {
        if (strstr(said, ".fs ")) {
            qemu_boot_said = 1;
            qemu_boot_shown = text_on_screen() && !strstr(qemu_said(), "desktop");
        }
        hold_read(read_held + 1);
        let_read(read_held++);
        wait_ms(1);
        said = qemu_said();
    }
    let_read(read_held);
    by_reads = false;
}

// Waits for the desktop to come up, and returns what the console has
// printed.
const char* desk_boot(void) {
    if (by_reads) boot_watched();
    const char* said = qemu_said();
    for(int waited=0; !strstr(said, "desktop") && waited < BOOTS; waited += STEP) {
        wait_ms(STEP);
        said = qemu_said();
    }
    return(said);
}

// The name of each key is copied before it is used, because the name
// key_of() returns is valid only until the next call.
void desk_type(const char* typed) {
    for(; *typed; typed++) {
        bool shift;
        char* held = text("%s", key_of(*typed, &shift));
        if (shift) key("shift", true);
        key(held, true);
        key(held, false);
        if (shift) key("shift", false);
        free(held);
    }
}

void desk_key(const char* name, const char* with) {
    bool shift;
    char* held = text("%s", name[1] ? name : key_of(name[0], &shift));
    if (with) key(with, true);
    key(held, true);
    key(held, false);
    if (with) key(with, false);
    free(held);
}

static const char POSITION[] = "{\"type\": \"abs\", \"data\": {\"axis\": \"x\", \"value\": %d}}, "
                               "{\"type\": \"abs\", \"data\": {\"axis\": \"y\", \"value\": %d}}";

void desk_pointer(int x, int y) {
    event(POSITION, x * 0x8000 / W + 1, y * 0x8000 / H + 1);
}

// The device drops a report when its queue is full.
void desk_moves(int x0, int y0, int x1, int y1) {
    for(int at=1; at <= abs(x1 - x0); at++) {
        int x = x0 + (x1 > x0 ? at : -at), y = y0 + (y1 > y0 ? at : -at);
        event_now(POSITION, x * 0x8000 / W + 1, y * 0x8000 / H + 1);
    }
    taken();
}

void desk_button(bool down) {
    event("{\"type\": \"btn\", \"data\": {\"down\": %s, \"button\": \"left\"}}", down ? "true" : "false");
}

void desk_turns(int turns) {
    wait_ms(turns * TURN);
}

// Returns true if a pixel of the dump has any light in it.
static bool lit_at(const uint8_t* samples, int w, int x, int y) {
    const uint8_t* p = samples + ((size_t)y * w + x) * 3;
    return((299 * p[0] + 587 * p[1] + 114 * p[2]) / 1000 != 0);
}

// Reads the screen from a dump that QEMU makes.  The dump has three
// samples for each pixel, and a pixel is black if it has no light in it.
// With SCALE, one pixel of the display is a block of the dump's pixels,
// and the pixel in the middle of the block is the one used.
const uint8_t* desk_screen(void) {
    char* path = text("%s/screen.ppm", tmp);
    int scale = qemu_scale;
    command("{\"execute\": \"screendump\", \"arguments\": {\"filename\": \"%s\"}}", path);
    wait_ms(300);
    FILE* in = fopen(path, "rb");
    int w = 0, h = 0, most = 0;
    if (in == NULL || fscanf(in, "P6 %d %d %d", &w, &h, &most) != 3 || w != W * scale || h != H * scale) {
        fprintf(stderr, "QEMU: the screen it dumped is %d by %d, and is to be %d by %d\n", w, h, W * scale, H * scale);
        exit(EXIT_FAILURE);
    }
    fgetc(in);
    uint8_t* samples = malloc((size_t)w * h * 3);
    if (fread(samples, 3, (size_t)w * h, in) != (size_t)w * h) fail(path);
    fclose(in);
    free(path);
    bool exact = true;
    for(int y=0; y < H; y++) {
        for(int x=0; x < W; x++) {
            bool lit = lit_at(samples, w, x * scale + scale / 2, y * scale + scale / 2);
            for(int by=0; by < scale; by++) {
                for(int bx=0; bx < scale; bx++) exact = exact && lit_at(samples, w, x * scale + bx, y * scale + by) == lit;
            }
            screen[(size_t)y * W + x] = !lit;
        }
    }
    free(samples);
    qemu_shots++;
    qemu_inexact += !exact;
    return(screen);
}

// The Forth machine's memory is in the guest's memory, starting at the
// address the kernel has the image at (qemu_image()).  desk_memory() has
// QEMU save all of it to a file, and reads the file.
static uint64_t image_at;

void qemu_image(uint64_t address) {
    image_at = address;
}

const uint8_t* desk_memory(size_t* bytes) {
    static unsigned char* memory;
    char* path = text("%s/memory", tmp);
    wait_ms(TURN);
    qemu_memory(image_at, (uint64_t)CELL_BYTES << ADDR_BITS, path);
    free(memory);
    *bytes = file_bytes(path, &memory);
    if (!*bytes) fail(path);
    free(path);
    return(memory);
}

void desk_block(long n, int count, uint8_t* bytes) {
    wait_ms(500);
    FILE* in = fopen(disk, "rb");
    memset(bytes, 0, (size_t)count * DISK_BLOCK);
    if (in == NULL || fseek(in, n * DISK_BLOCK, SEEK_SET) || !fread(bytes, 1, (size_t)count * DISK_BLOCK, in)) fail(disk);
    fclose(in);
}
