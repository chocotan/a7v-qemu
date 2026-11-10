/* SPDX-License-Identifier: GPL-2.0-only */
/* Abort-path interposer for the isolated M5 UI bring-up.
 *
 * The original AP dies in a plain SIGABRT (Abort PC=0x7ff76dad88 == libc gsignal+0xe0)
 * before the first LCD frame; neither the app stderr file nor the guest exception
 * monitor names the caller. With A7M5_UI_TRACE_ABORT=1 this module prints one
 * "A7M5_ABORT_FRAME" line per unwind frame (module + offset) to /dev/console and to
 * fd 2, then re-enters the original path unchanged. Without the flag every entry
 * point forwards directly, so the module is inert for all other guest processes.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TRACE_FRAMES 32
#define USER_SPACE_END 0x8000000000ULL

static int trace_console = -1;
static volatile int dump_done;

static int trace_enabled(void)
{
    const char *flag = getenv("A7M5_UI_TRACE_ABORT");
    return flag && flag[0] == '1' && flag[1] == '\0';
}

/* Exploration only: with A7M5_UI_ABORT_CONTINUE=1 a model system error is logged and the
 * assertion returns instead of aborting, so one run can enumerate every remaining refusal
 * instead of one per run. Any frame captured under this flag is diagnostic, never accepted. */
static int continue_enabled(void)
{
    const char *flag = getenv("A7M5_UI_ABORT_CONTINUE");
    return flag && flag[0] == '1' && flag[1] == '\0';
}

static int pins_enabled(void)
{
    const char *flag = getenv("A7M5_UI_TRACE_PINS");
    return flag && flag[0] == '1' && flag[1] == '\0';
}

static void emit(const char *text, int length);

/* Diagnostic snapshot of the original pin-manager BSS at the failing assert. The offsets are
 * the actual appFw.so virtual addresses from the topology proc and its constructor, not a
 * reconstructed Sony data model. No value is written back. */
static void dump_original_pins(void *const frames[], int count)
{
    static const unsigned long topology = 0xa231000, status = 0xa231360;
    static const unsigned long descriptors = 0xa231a20, descriptor_end = 0xa231b40;
    unsigned char *base = NULL;
    int index;
    char line[256];
    if (!pins_enabled()) return;
    for (index = 0; index < count; index++) {
        Dl_info info;
        if (dladdr(frames[index], &info) && info.dli_fname &&
            strstr(info.dli_fname, "/appFw.so")) {
            base = (unsigned char *)info.dli_fbase;
            break;
        }
    }
    if (!base) return;
    for (index = 0; index < 50; index++) {
        unsigned char raw[24];
        unsigned long value;
        memcpy(raw, base + topology + index * 24, sizeof raw);
        memcpy(&value, raw + 16, sizeof value);
        if (!raw[0] && !raw[8] && !value) continue;
        int length = snprintf(line, sizeof line, "A7M5_PIN_TOPOLOGY i=%d raw=%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x\n",
                              index, raw[0],raw[1],raw[2],raw[3],raw[4],raw[5],raw[6],raw[7],
                              raw[8],raw[9],raw[10],raw[11],raw[12],raw[13],raw[14],raw[15],
                              raw[16],raw[17],raw[18],raw[19],raw[20],raw[21],raw[22],raw[23]);
        emit(line, length);
    }
    for (index = 0; index < 50; index++) {
        unsigned char raw[24];
        memcpy(raw, base + status + index * 24, sizeof raw);
        if (!raw[0] && !raw[8] && !raw[16]) continue;
        int length = snprintf(line, sizeof line, "A7M5_PIN_STATUS i=%d raw=%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x\n",
                              index, raw[0],raw[1],raw[2],raw[3],raw[4],raw[5],raw[6],raw[7],
                              raw[8],raw[9],raw[10],raw[11],raw[12],raw[13],raw[14],raw[15],
                              raw[16],raw[17],raw[18],raw[19],raw[20],raw[21],raw[22],raw[23]);
        emit(line, length);
        /* The table holds the actual user-space descriptor pointers; read the pointees rather
         * than guessing which caller stack slot survived the compare. */
        for (int side = 0; side < 2; side++) {
            uintptr_t pointer;
            unsigned int descriptor[4];
            memcpy(&pointer, raw + side * 16, sizeof pointer);
            if (pointer < 0x10000ULL || pointer >= USER_SPACE_END) continue;
            memcpy(descriptor, (const void *)pointer, sizeof descriptor);
            length = snprintf(line, sizeof line, "A7M5_PIN_STATUS_DESC i=%d side=%d ptr=%#lx words=%08x/%08x/%08x/%08x\n",
                              index, side, (unsigned long)pointer,
                              descriptor[0], descriptor[1], descriptor[2], descriptor[3]);
            emit(line, length);
        }
    }
    for (unsigned long at = descriptors; at < descriptor_end; at += 16) {
        unsigned int words[4];
        memcpy(words, base + at, sizeof words);
        int length = snprintf(line, sizeof line, "A7M5_PIN_DESC off=%#lx words=%08x/%08x/%08x/%08x\n",
                              at, words[0], words[1], words[2], words[3]);
        emit(line, length);
    }
}

static void emit(const char *text, int length)
{
    if (length <= 0) return;
    if (trace_console >= 0) (void)!write(trace_console, text, (size_t)length);
    (void)!write(2, text, (size_t)length);
}

static void frame_line(const char *kind, int index, void *pc)
{
    char line[512];
    Dl_info info;
    const char *module = "?";
    unsigned long offset = 0;
    int length;

    if (dladdr(pc, &info) && info.dli_fname) {
        module = info.dli_fname;
        offset = (unsigned long)pc - (unsigned long)info.dli_fbase;
    }
    length = snprintf(line, sizeof line, "%s %d pc=%p module=%s offset=%#lx\n",
                      kind, index, pc, module, offset);
    emit(line, length);
}

static void dump_pin_frame(uintptr_t *fp, void *pc)
{
    Dl_info info;
    unsigned long offset;
    char line[512];
    unsigned int words[12];
    int length;
    if (!pins_enabled() || !dladdr(pc, &info) || !info.dli_fname ||
        !strstr(info.dli_fname, "/appFw.so")) return;
    offset = (unsigned long)pc - (unsigned long)info.dli_fbase;
    /* sp == x29 in both frames. 0x3a9df78 is the failed first pin comparison; its stack holds
     * the two status words and the two normalized 16B descriptors. 0x3b260b4 is its caller;
     * sp+120/sp+136 still hold the original descriptors copied from the topology tables. */
    if (offset == 0x3a9df78) {
        memcpy(words, fp + 8, 44);
        length = snprintf(line, sizeof line,
                          "A7M5_PIN_COMPARE status=%08x/%08x normalized=%08x/%08x/%08x/%08x:%08x/%08x/%08x/%08x\n",
                          words[0], words[1], words[2], words[3], words[4], words[5],
                          words[6], words[7], words[8], words[9]);
        emit(line, length);
    } else if (offset == 0x3b260b4) {
        memcpy(words, fp + 15, 32);
        length = snprintf(line, sizeof line,
                          "A7M5_PIN_ORIGINAL a=%08x/%08x/%08x/%08x b=%08x/%08x/%08x/%08x\n",
                          words[0], words[1], words[2], words[3],
                          words[4], words[5], words[6], words[7]);
        emit(line, length);
    }
}

/* x29 chain: only valid for the callee frames that keep frame pointers. */
static void frame_chain(void)
{
    uintptr_t *fp = (uintptr_t *)__builtin_frame_address(0);
    int index = 0;

    while (index < TRACE_FRAMES) {
        uintptr_t ret, next;

        if (((uintptr_t)fp & 0xf) || (uintptr_t)fp < 0x10000ULL || (uintptr_t)fp >= USER_SPACE_END) break;
        ret = fp[1];
        next = fp[0];
        if (!ret) break;
        frame_line("A7M5_ABORT_CHAIN", index++, (void *)ret);
        /* ret lives in the caller of the frame at fp; the caller's own frame is next. */
        if (next > (uintptr_t)fp && next < USER_SPACE_END && !(next & 0xf))
            dump_pin_frame((uintptr_t *)next, (void *)ret);
        if (next <= (uintptr_t)fp) break;
        fp = (uintptr_t *)next;
    }
}

static void dump(const char *reason)
{
    char line[256];
    void *frames[TRACE_FRAMES];
    int count, index, length;

    if (dump_done) return;              /* one dump per process, never recurse */
    dump_done = 1;

    length = snprintf(line, sizeof line, "A7M5_ABORT_TRACE reason=%s pid=%d\n", reason, (int)getpid());
    emit(line, length);
    count = backtrace(frames, TRACE_FRAMES);
    for (index = 0; index < count; index++) frame_line("A7M5_ABORT_FRAME", index, frames[index]);
    frame_chain();
    dump_original_pins(frames, count);
    length = snprintf(line, sizeof line, "A7M5_ABORT_END unwind=%d\n", count);
    emit(line, length);
}

/* Fallback for aborts that never reach the interposed PLT entry (libc internals). */
static void on_abort_signal(int signal_number)
{
    (void)signal_number;
    dump("signal");
    signal(SIGABRT, SIG_DFL);
    raise(SIGABRT);
}

__attribute__((constructor)) static void install(void)
{
    struct sigaction action;

    if (!trace_enabled()) return;
    trace_console = open("/dev/console", O_WRONLY | O_NOCTTY | O_CLOEXEC);
    memset(&action, 0, sizeof action);
    action.sa_handler = on_abort_signal;
    sigemptyset(&action.sa_mask);
    (void)sigaction(SIGABRT, &action, NULL);
}

void abort(void)
{
    static void (*native)(void);

    if (trace_enabled()) dump("abort");
    if (!native) {
        void *symbol = dlsym(RTLD_NEXT, "abort");
        memcpy(&native, &symbol, sizeof(native));
    }
    if (native) native();
    signal(SIGABRT, SIG_DFL);
    raise(SIGABRT);
    _exit(134);
}

void __assert_fail(const char *assertion, const char *file, unsigned int line, const char *function)
{
    static void (*native)(const char *, const char *, unsigned int, const char *);
    char reason[192];

    if (trace_enabled()) {
        snprintf(reason, sizeof reason, "assert:%s:%u:%s:%s", function ? function : "?",
                 line, file ? file : "?", assertion ? assertion : "?");
        dump(reason);
    }
    if (function && continue_enabled() && !strcmp(function, "void lib::assert::notify_model_system_error()")) {
        char line_text[320];
        int length = snprintf(line_text, sizeof line_text,
                              "A7M5_MODEL_ERROR_CONTINUED file=%s line=%u pid=%d\n",
                              file ? file : "?", line, (int)getpid());
        emit(line_text, length);
        return;
    }
    if (!native) {
        void *symbol = dlsym(RTLD_NEXT, "__assert_fail");
        memcpy(&native, &symbol, sizeof(native));
    }
    if (native) native(assertion, file, line, function);
    signal(SIGABRT, SIG_DFL);
    raise(SIGABRT);
    _exit(134);
}

void __stack_chk_fail(void)
{
    static void (*native)(void);

    if (trace_enabled()) dump("stack_chk");
    if (!native) {
        void *symbol = dlsym(RTLD_NEXT, "__stack_chk_fail");
        memcpy(&native, &symbol, sizeof(native));
    }
    if (native) native();
    signal(SIGABRT, SIG_DFL);
    raise(SIGABRT);
    _exit(134);
}
