#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include "input_abi.h"
#include "../services/virtual-input/abi.h"

static _Atomic(void *) receive_symbol, size_symbol, source_symbol;
static atomic_uint observations;
static atomic_int reader_bind_attempted;

static void bind_virtual_input_reader(void)
{
    const char *enabled = getenv("A7M5_UI_VIRTUAL_INPUT");
    int expected = 0;
    if (!enabled || strcmp(enabled, "1") ||
        !atomic_compare_exchange_strong(&reader_bind_attempted, &expected, 1)) return;
    int saved_errno = errno;
    int fd = open("/dev/a7m5-virtual-input", O_RDONLY | O_CLOEXEC);
    int rc = fd < 0 ? -errno : ioctl(fd, VP_BIND_READER, 0);
    int result_errno = errno;
    if (fd >= 0 && close(fd) && !rc) { rc = -errno; result_errno = errno; }
    char text[240];
    int n = snprintf(text, sizeof(text),
        "M5_VINPUT_READER_BIND pid=%ld rc=%d errno=%d original_receive_unaffected=1\n",
        (long)getpid(), rc, result_errno);
    if (n > 0 && (size_t)n < sizeof(text)) (void)write(2, text, (size_t)n);
    errno = saved_errno;
}
static void *resolve(_Atomic(void *) *slot, const char *name)
{
    void *symbol = atomic_load_explicit(slot, memory_order_acquire);
    if (!symbol) {
        symbol = dlsym(RTLD_NEXT, name);
        if (!symbol) _exit(126); /* Cannot observe a missing original implementation. */
        atomic_store_explicit(slot, symbol, memory_order_release);
    }
    return symbol;
}

static void observe_mp_receive(uint32_t queue,void *message)
{
    static atomic_uint records;
    if ((queue!=0x831f09d0 && queue!=0x831f09d1) || !message) return;
    const char *flag=getenv("A7M5_UI_TRACE_MP");
    if (!flag || strcmp(flag,"1") || atomic_load(&records)>=16) return;
    m5_message_u32_fn size,source;
    void *symbol=resolve(&size_symbol,"osal_msg_size"); memcpy(&size,&symbol,sizeof size);
    symbol=resolve(&source_symbol,"osal_get_msg_src"); memcpy(&source,&symbol,sizeof source);
    uint32_t bytes=size(message),origin=source(message);
    int snapshot=queue==0x831f09d0 && origin==0x929009cf && bytes>=8 && bytes<=4096;
    int local=queue==0x831f09d1 && origin==0x831f09d0 && bytes==4;
    if (!snapshot && !local) return;
    unsigned ticket=atomic_fetch_add(&records,1); if (ticket>=16) return;
    unsigned captured=bytes<80 ? bytes:80; unsigned char raw[80]; char hex[161],text[420];
    memcpy(raw,message,captured);
    for (unsigned i=0;i<captured;i++) { hex[2*i]="0123456789abcdef"[raw[i]>>4]; hex[2*i+1]="0123456789abcdef"[raw[i]&15]; }
    hex[2*captured]=0;
    uint32_t type; memcpy(&type,raw,4);
    int length=snprintf(text,sizeof text,
        "M5_MP_RECV n=%u pid=%ld queue=%08x source=%08x size=%u type=%u captured=%u raw=%s before_original_dispatch=1\n",
        ticket,(long)getpid(),queue,origin,bytes,type,captured,hex);
    if (length>0 && (size_t)length<sizeof text) (void)write(2,text,(size_t)length);
}

/* M5 0x69e0/69ec and 0x3e10 consume W2: timeout is int32_t, not long. */
__attribute__((visibility("default")))
int osal_rcv_msg_tmo(uint32_t queue, void **message, int32_t timeout)
{
    int incoming_errno = errno;
    m5_receive_fn receive;
    void *symbol = resolve(&receive_symbol,"osal_rcv_msg_tmo");
    memcpy(&receive,&symbol,sizeof receive);
    errno = incoming_errno;
    int rc = receive(queue,message,timeout);
    int native_errno = errno;
    if (!rc) { bind_virtual_input_reader(); observe_mp_receive(queue,message ? *message:NULL); }
    if (queue == M5_ORIGINAL_INPUT_QUEUE && !rc && message && *message &&
        atomic_load_explicit(&observations,memory_order_relaxed) < 64) {
        m5_message_u32_fn size, source;
        symbol = resolve(&size_symbol,"osal_msg_size");
        memcpy(&size,&symbol,sizeof size);
        symbol = resolve(&source_symbol,"osal_get_msg_src");
        memcpy(&source,&symbol,sizeof source);
        uint32_t bytes = size(*message);
        if (bytes == 32) {
            unsigned ticket = atomic_fetch_add_explicit(&observations,1,memory_order_relaxed);
            if (ticket < 64) {
                struct m5_infra_input_event32 packet;
                unsigned char raw[32];
                uint32_t origin = source(*message);
                memcpy(&packet,*message,sizeof packet);
                memcpy(raw,&packet,sizeof raw);
                char hex[65], text[512];
                for (unsigned i = 0; i < sizeof raw; ++i) {
                    hex[2*i] = "0123456789abcdef"[raw[i] >> 4];
                    hex[2*i+1] = "0123456789abcdef"[raw[i] & 15];
                }
                hex[64] = 0;
                int n = snprintf(text,sizeof text,
                    "M5_KEY_RECV n=%u pid=%ld id=%08x rc=0 source=%08x size=32 code=%08x status=%d prev=%d ex=%d repeat=%d from=%d inh=%u raw=%s\n",
                    ticket,(long)getpid(),queue,origin,packet.event_code,packet.status,
                    packet.prev_status,packet.ex_info,packet.repeat,packet.from_type,packet.inh,hex);
                if (n > 0 && (size_t)n < sizeof text) (void)write(2,text,(size_t)n);
            }
        }
    }
    errno = native_errno;
    return rc;
}
