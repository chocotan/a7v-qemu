/* One owner process for the resident virtual-input device; commands arrive on a local FIFO. */
#define _POSIX_C_SOURCE 200809L
#include "key_protocol.h"
#include <virtual_input_config_generated.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t interrupted;
static void interrupt_key(int signal_number) { interrupted=signal_number; }
static const char *key_name(vp_u32 key)
{
    static const char *const names[]={"UP","LEFT","DOWN","MENU","ENTER","RIGHT"};
    static const vp_u32 codes[]={3,0x15,0x30,0x1ab,0x1ac,0x1af};
    for (unsigned i=0;i<VP_KEY_COUNT;++i) if (key==codes[i]) return names[i];
    return "?";
}
static int wait_50ms(void)
{
    if (interrupted) { errno=EINTR; return -1; }
    const struct timespec delay={0,50000000};
    return nanosleep(&delay,NULL);
}
static int snapshot(int fd,struct vp_snapshot *out)
{
    memset(out,0,sizeof(*out));
    int rc=ioctl(fd,VP_READBACK,out);
    if (rc) return rc<0 ? -errno : -EPROTO;
    return 0;
}
static void print_snapshot(unsigned sequence,const struct vp_snapshot *s,int rc)
{
    printf("M5_VKEY_STATE seq=%u rc=%d lease=%#llx qid=%#x active=%u reader=%u pending=%u uncertain=%u retained=%u serial=%llu generation=%llu status_ok=%llu status_unknown=%llu status_rejected=%llu\n",
           sequence,rc,(unsigned long long)s->lease,s->qid,s->active,s->reader_bound,s->pending,
           s->uncertain,s->retained,(unsigned long long)s->event_serial,
           (unsigned long long)s->generation,(unsigned long long)s->status_ok,
           (unsigned long long)s->status_unknown,(unsigned long long)s->status_rejected);
}
static int edge(int fd,vp_u32 key,int down,struct vp_snapshot *out)
{
    struct vp_edge packet={key,0,down,0};
    ssize_t written=write(fd,&packet,sizeof(packet));
    int rc=written==(ssize_t)sizeof(packet) ? 0 : written<0 ? -errno : -EIO;
    int read_rc=snapshot(fd,out);
    unsigned position; for (position=0;position<VP_KEY_COUNT;++position) if (out->keys[position].key_code==key) break;
    int observed=position<VP_KEY_COUNT ? out->keys[position].status : (int)VP_STATUS_UNKNOWN;
    printf("M5_VKEY_EDGE key=%s status=%d write_rc=%d readback_rc=%d observed_status=%d serial=%llu enqueue_only=1 ap_consumption=unverified\n",
           key_name(key),down,rc,read_rc,observed,
           (unsigned long long)out->event_serial);
    fflush(stdout);
    if (!rc) {
        if (read_rc) rc=read_rc;
        else if (position==VP_KEY_COUNT || observed!=down || out->pending || out->uncertain || out->retained) rc=-EIO;
    }
    return rc;
}
static int command(int fd,const struct vp_key_command *cmd,unsigned sequence,unsigned *held,int *failed)
{
    struct vp_snapshot before={0},after={0};
    int rc=0;
    if (*failed && cmd->action!=VP_CMD_SNAPSHOT && cmd->action!=VP_CMD_QUIT) rc=-EBUSY;
    else if (cmd->action==VP_CMD_SNAPSHOT) {
        rc=snapshot(fd,&after); print_snapshot(sequence,&after,rc);
    } else if (cmd->action==VP_CMD_QUIT) return 0;
    else if (cmd->action==VP_CMD_ON || cmd->action==VP_CMD_OFF) {
        unsigned bit=cmd->key==3?0:cmd->key==0x15?1:cmd->key==0x30?2:cmd->key==0x1ab?3:cmd->key==0x1ac?4:5;
        int down=cmd->action==VP_CMD_ON;
        if (down==!!(*held&(1u<<bit))) rc=-EALREADY;
        else {
            rc=snapshot(fd,&before);
            if (!rc) {
                if (down) *held|=1u<<bit;
                rc=edge(fd,cmd->key,down,&after);
            }
            if (!rc && (after.event_serial!=before.event_serial+1 || after.generation!=before.generation+1)) rc=-EIO;
            if (!rc && !down) *held&=~(1u<<bit);
        }
    } else if (cmd->action==VP_CMD_TAP) {
        unsigned bit=cmd->key==3?0:cmd->key==0x15?1:cmd->key==0x30?2:cmd->key==0x1ab?3:cmd->key==0x1ac?4:5;
        rc=snapshot(fd,&before);
        int attempted=!rc;
        if (attempted) *held|=1u<<bit;
        int on_rc=rc ? rc : edge(fd,cmd->key,1,&after);
        int wait_rc=on_rc ? 0 : wait_50ms();
        int wait_errno=wait_rc ? errno : 0;
        /* A write error may follow enqueue; still attempt release without claiming it succeeded. */
        int off_rc=attempted ? edge(fd,cmd->key,0,&after) : -ECANCELED;
        if (!off_rc) *held&=~(1u<<bit);
        rc=on_rc ? on_rc : off_rc ? off_rc : wait_rc ? -wait_errno : 0;
        if (!on_rc && !off_rc && (after.event_serial!=before.event_serial+2 || after.generation!=before.generation+2)) rc=-EIO;
        printf("M5_VKEY_TAP key=%s on_rc=%d wait_rc=%d wait_errno=%d off_rc=%d release_uncertain=%u ap_consumption=unverified\n",
               key_name(cmd->key),on_rc,wait_rc,wait_errno,off_rc,attempted&&off_rc!=0);
    } else rc=-EINVAL;
    if (rc) *failed=1;
    printf("M5_VKEY_COMMAND seq=%u action=%d key=%s rc=%d held=%#x\n",
           sequence,cmd->action,key_name(cmd->key),rc,*held);
    return rc;
}
static int run(int argc,char **argv)
{
    if (argc!=4 || strcmp(argv[1],"daemon")) {
        fputs("usage: a7m5-virtual-key daemon FIFO 0xNONZERO_LEASE\n",stderr); return 2;
    }
    vp_u64 lease; if (vp_key_parse_u64(argv[3],&lease)) return 2;
    struct sigaction handler={0}; handler.sa_handler=interrupt_key;
    if (sigemptyset(&handler.sa_mask) || sigaction(SIGINT,&handler,NULL) || sigaction(SIGTERM,&handler,NULL)) return 3;
    int fd=open("/dev/a7m5-virtual-input",O_RDWR|O_CLOEXEC);
    if (fd<0) {
        int error=errno; perror("virtual-input open");
        fprintf(stderr,"M5_VKEY_READY_REFUSED rc=%d stage=open\n",-error); return 3;
    }
    struct vp_activation activation={lease,VP_ABI_VERSION,VP_MAIN_RECV_READY};
    if (ioctl(fd,VP_ACTIVATE,&activation)) {
        int error=errno; perror("virtual-input activate");
        fprintf(stderr,"M5_VKEY_READY_REFUSED rc=%d stage=activate\n",-error); close(fd); return 4;
    }
    struct vp_snapshot state; int rc=snapshot(fd,&state);
    if (rc || state.lease!=lease || !state.active || !state.reader_bound || state.qid!=A7M5_INPUT_STATUS_QID ||
        state.pending || state.uncertain || state.retained || state.event_serial || state.generation!=1) {
        fprintf(stderr,"M5_VKEY_READY_REFUSED rc=%d\n",rc); close(fd); return 5;
    }
    print_snapshot(0,&state,0); puts("M5_VKEY_READY owner=single-long-lived-process"); fflush(stdout);
    unsigned held=0,sequence=0; int failed=0,done=0;
    while (!done) {
        FILE *input=fopen(argv[2],"r");
        if (!input) { rc=errno; break; }
        char line[80];
        while (fgets(line,sizeof(line),input)) {
            struct vp_key_command cmd;
            if (vp_key_parse(line,&cmd)) {
                ++sequence; failed=1; if (!rc) rc=-EINVAL;
                printf("M5_VKEY_COMMAND seq=%u action=0 key=? rc=%d held=%#x\n",sequence,-EINVAL,held);
            } else if (cmd.action==VP_CMD_QUIT) {
                ++sequence; done=1;
            } else {
                int command_rc=command(fd,&cmd,++sequence,&held,&failed);
                if (command_rc && !rc) rc=command_rc;
            }
            fflush(stdout);
            if (done || interrupted) break;
        }
        if (ferror(input) && !interrupted) rc=errno ? errno:EIO;
        fclose(input);
        if (interrupted) break;
    }
    /* No implicit release on normal commands, but shutdown always attempts every held key once. */
    for (unsigned i=0;i<VP_KEY_COUNT;++i) if (held&(1u<<i)) {
        static const vp_u32 codes[]={3,0x15,0x30,0x1ab,0x1ac,0x1af};
        int off=edge(fd,codes[i],0,&state); if (off) { rc=off; failed=1; } else held&=~(1u<<i);
    }
    if (close(fd) && !rc) rc=errno;
    printf("M5_VKEY_DONE rc=%d interrupted=%d held=%#x failed=%d\n",rc,interrupted,held,failed); fflush(stdout);
    return rc || failed ? 1:0;
}
#ifdef __aarch64__
extern int __libc_start_main(int (*)(int,char **),int,char **,void (*)(void),void (*)(void),void (*)(void),void *);
__asm__(".global _start\n.type _start,%function\n_start:\nmov x0,sp\nbl entry\nbrk #0\n");
__attribute__((noreturn)) void entry(unsigned long *stack)
{
    __libc_start_main(run,(int)stack[0],(char **)(stack+1),0,0,0,stack); __builtin_trap();
}
#else
int main(int argc,char **argv) { return run(argc,argv); }
#endif
