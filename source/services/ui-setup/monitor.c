/* SPDX-License-Identifier: GPL-2.0-only */
#define _GNU_SOURCE
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <limits.h>
#include "monitor.h"

static int generation_value(m5_setup_u64 *out)
{
    const char *clock=getenv("A7M5_UI_SETUP_CLOCK");
    const char *text=getenv("A7M5_UI_SETUP_GENERATION"),*p;
    m5_setup_u64 n=0;
    if (!clock || strcmp(clock,A7M5_UI_SETUP_CLOCK) || !text || !*text) return -1;
    for (p=text;*p;p++) {
        unsigned d=(unsigned char)*p-'0';
        if (d>9 || n>(ULLONG_MAX-d)/10) return -1;
        n=n*10+d;
    }
    if (!n) return -1;
    *out=n; return 0;
}
static int request_call(int fd,struct m5_setup_request *r)
{
    struct m5_setup_request sent=*r;
    int rc=ioctl(fd,M5_SETUP_IOCTL,r);
    if (rc<0) return -1;
    if (rc || r->version!=sent.version || r->operation!=sent.operation ||
        r->id!=sent.id || r->bytes!=sent.bytes || r->generation!=sent.generation ||
        r->qid!=sent.qid || r->source!=sent.source || r->reserved) {
        errno=EPROTO; return -1;
    }
    return 0;
}
static int finish_fd(int fd,int rc,int success_errno)
{
    int error=errno;
    int closed=close(fd);
    if (rc<0) { errno=error; return rc; }
    if (closed) return -1;
    errno=success_errno; return rc;
}
int a7m5_setup_monitor_backup(unsigned operation,uint32_t id,uint32_t subsystem,void *data,int count)
{
    struct m5_setup_request r={.version=M5_SETUP_ABI,.operation=operation,.id=id};
    int fd,entry=errno,rc=-1;
    unsigned char wanted=0;
    if (m5_setup_selected() && m5_setup_default_id(id)) {
        static uint32_t logged; unsigned bit=1U<<(id&31U);
        if (!(logged&bit)) { logged|=bit; dprintf(2,"M5_SETUP_DEFAULT id=%08x origin=virtual-zero-v1\n",id); }
        if (operation==M5_SETUP_SIZE) { errno=entry; return 1; }
        if (operation!=M5_SETUP_READ || count!=1) { errno=EINVAL; return -1; }
        if (!data) { errno=EFAULT; return -1; }
        *(unsigned char *)data=0; errno=entry; return 1;
    }
    if (!m5_setup_selected() || !m5_setup_id(id) || generation_value(&r.generation) ||
        (operation!=M5_SETUP_SIZE && operation!=M5_SETUP_READ && operation!=M5_SETUP_WRITE) ||
        (operation==M5_SETUP_WRITE && (subsystem&0xffffU)!=(id>>16)) ||
        (operation!=M5_SETUP_SIZE && count!=1)) { errno=EINVAL; return -1; }
    if (operation!=M5_SETUP_SIZE && !data) { errno=EFAULT; return -1; }
    r.bytes=operation==M5_SETUP_SIZE ? 0:1;
    if (operation==M5_SETUP_WRITE) r.data[0]=wanted=*(const unsigned char *)data;
    fd=open(M5_SETUP_DEVICE,O_RDWR|O_CLOEXEC);
    if (fd<0) return -1;
    if (request_call(fd,&r)) goto done;
    if (r.result!=1) { errno=EPROTO; goto done; }
    if (operation==M5_SETUP_WRITE) {
        if (r.data[0]!=wanted) { errno=EIO; goto done; }
        r.operation=M5_SETUP_READ; r.data[0]=255; r.result=-1;
        /* Even setters which ignore rc get an independent same-authority readback. */
        if (request_call(fd,&r)) goto done;
        if (r.result!=1 || r.data[0]!=wanted) { errno=EIO; goto done; }
    }
    if (operation==M5_SETUP_READ) *(unsigned char *)data=r.data[0];
    rc=1; /* Original fixed-size Backup_write/read/nread return copied byte count. */
done:
    return finish_fd(fd,rc,entry);
}
int a7m5_setup_monitor_media_multi(uint32_t *ids,void **destinations)
{
    struct m5_setup_request r={.version=M5_SETUP_ABI,.operation=M5_SETUP_MEDIA_READ,.bytes=32};
    unsigned char raw[A7M5_UI_SETUP_MEDIA_BYTES];
    uint32_t base;
    unsigned i;
    int fd,entry=errno,rc=-1;
    if (!ids || !destinations) { errno=EFAULT; return -1; }
    base=ids[0];
    if (!m5_setup_selected() || !m5_setup_media_selected() || generation_value(&r.generation) ||
        base<A7M5_UI_SETUP_MEDIA_BASE ||
        base-A7M5_UI_SETUP_MEDIA_BASE>=A7M5_UI_SETUP_MEDIA_SLOTS*A7M5_UI_SETUP_MEDIA_BYTES ||
        (base-A7M5_UI_SETUP_MEDIA_BASE)%A7M5_UI_SETUP_MEDIA_BYTES) { errno=EINVAL; return -1; }
    for (i=0;i<A7M5_UI_SETUP_MEDIA_BYTES;i++) {
        if (ids[i]!=base+i) { errno=EINVAL; return -1; }
        if (!destinations[i]) { errno=EFAULT; return -1; }
    }
    if (ids[A7M5_UI_SETUP_MEDIA_BYTES]) { errno=EINVAL; return -1; }
    fd=open(M5_SETUP_DEVICE,O_RDWR|O_CLOEXEC);
    if (fd<0) return -1;
    for (i=0;i<A7M5_UI_SETUP_MEDIA_BYTES;i+=sizeof(r.data)) {
        r.id=base+i; r.result=-1;
        if (request_call(fd,&r)) goto done;
        if (r.result!=(int)sizeof(r.data)) { errno=EPROTO; goto done; }
        memcpy(raw+i,r.data,sizeof(r.data));
    }
    rc=A7M5_UI_SETUP_MEDIA_BYTES;
done:
    rc=finish_fd(fd,rc,entry);
    if (rc<0) return rc;
    /* No caller output is published until both chunks and close have succeeded. */
    for (i=0;i<A7M5_UI_SETUP_MEDIA_BYTES;i++) *(unsigned char *)destinations[i]=raw[i];
    return rc;
}
static unsigned word(const unsigned char *p)
{ return (unsigned)p[0]|((unsigned)p[1]<<8)|((unsigned)p[2]<<16)|((unsigned)p[3]<<24); }
int a7m5_setup_monitor_direct(void *envelope,int (*original)(uint32_t,void *))
{
    struct m5_setup_request r={.version=M5_SETUP_ABI,.operation=M5_SETUP_CLOCK_BEGIN,
                               .bytes=32,.qid=A7M5_UI_SETUP_DATE_QID};
    unsigned char *p=envelope;
    int fd,rc,entry=errno,native_errno;
    if (!m5_setup_selected() || !original || !p || word(p)!=48 || word(p+4)!=M5_SETUP_SOURCE ||
        word(p+8) || word(p+12) || generation_value(&r.generation)) {
        errno=EINVAL; return M5_SETUP_SONY_ERROR;
    }
    memcpy(r.data,p+16,32);
    fd=open(M5_SETUP_DEVICE,O_RDWR|O_CLOEXEC);
    if (fd<0) return M5_SETUP_SONY_ERROR;
    if (request_call(fd,&r)) {
        (void)finish_fd(fd,-1,entry); return M5_SETUP_SONY_ERROR;
    }
    if (r.result) {
        errno=EPROTO;
        (void)finish_fd(fd,-1,entry); return M5_SETUP_SONY_ERROR;
    }
    errno=entry;
    rc=original(A7M5_UI_SETUP_DATE_QID,envelope); native_errno=errno;
    r.operation=M5_SETUP_CLOCK_END; r.result=rc;
    memcpy(r.data,p+16,32);
    if (request_call(fd,&r)) {
        (void)finish_fd(fd,-1,native_errno); return M5_SETUP_SONY_ERROR;
    }
    if (r.result!=rc) {
        errno=EPROTO;
        (void)finish_fd(fd,-1,native_errno); return M5_SETUP_SONY_ERROR;
    }
    if (finish_fd(fd,0,native_errno)<0) return M5_SETUP_SONY_ERROR;
    return rc;
}
