#include "internal.h"
#include "../ui/sha256.h"
#include <string.h>

static int map(struct display_core *c,uint64_t address,size_t bytes,int write,struct a7m5_ui_map *m)
{
    if(address<c->lcd.begin || address>=c->lcd.end || bytes>c->lcd.end-address ||
       c->io.map(c->io.user,address,bytes,write,m) || !m->data || m->capacity<bytes) return 5;
    return 0;
}
static int unmap(struct display_core *c,struct a7m5_ui_map *m)
{
    if(!m->data && !m->mapping) return 0;
    if(!c->io.unmap(c->io.user,m)) return 0;
    if(c->retained_count<4) c->retained[c->retained_count++]=*m;
    return 5;
}
int display_publish(struct display_core *c,uint64_t epoch,const struct fc_pixels *f,const unsigned char *pixels)
{
    if(!c || !f || !pixels || !epoch || !f->width || !f->height || f->format!=1 ||
       f->row_pixels<f->width || f->row_pixels>32767 || f->height>65535 ||
       f->bytes!=(uint64_t)f->row_pixels*f->height*2 || f->bytes>c->slot_bytes) return 5;
    pthread_mutex_lock(&c->lcd_mutex);
    struct a7m5_ui_map header={0},write={0},read={0};
    struct a7m5_display_lcd_header h={0},check={0};
    unsigned char digest[32]; int ok=0;
    uint64_t seq=c->lcd_sequence;
    if(seq>UINT64_MAX-2 || map(c,c->lcd.begin,4096,1,&header)) goto done;
    if(!seq) {
        for(size_t i=0;i<sizeof h;i++) if(header.data[i]) goto done;
    } else if(memcmp(header.data,"M5LCD001",8) ||
              __atomic_load_n((uint64_t *)(header.data+8),__ATOMIC_ACQUIRE)!=seq) goto done;
    h.sequence=seq+2; h.epoch=epoch; h.bitmap=f->bitmap; h.source_physical=f->physical;
    h.width=f->width; h.height=f->height; h.row_pixels=f->row_pixels; h.format=f->format;
    h.pixel_bytes=f->bytes; h.slot=(unsigned)((seq/2)&1);
    h.slot_physical=c->lcd.begin+4096+h.slot*c->slot_bytes;
    memcpy(h.magic,"M5LCD001",8); ui_sha256(pixels,(size_t)f->bytes,h.sha256);
    __atomic_store_n((uint64_t *)(header.data+8),seq+1,__ATOMIC_RELEASE);
    if(map(c,h.slot_physical,(size_t)f->bytes,1,&write)) goto done;
    memcpy(write.data,pixels,(size_t)f->bytes);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    /* Independently map and reread actual LCD storage, not the input copy. */
    if(map(c,h.slot_physical,(size_t)f->bytes,0,&read)) goto done;
    ui_sha256(read.data,(size_t)f->bytes,digest);
    if(memcmp(digest,h.sha256,32) || memcmp(read.data,pixels,(size_t)f->bytes)) goto done;
    if(unmap(c,&read)) { memset(&read,0,sizeof read); goto done; }
    memset(&read,0,sizeof read);
    if(unmap(c,&write)) { memset(&write,0,sizeof write); goto done; }
    memset(&write,0,sizeof write);
    memcpy(header.data,&h,8); memcpy(header.data+16,(const char *)&h+16,sizeof h-16);
    __atomic_store_n((uint64_t *)(header.data+8),h.sequence,__ATOMIC_RELEASE);
    if(map(c,c->lcd.begin,sizeof h,0,&read)) goto done;
    uint64_t before=__atomic_load_n((uint64_t *)(read.data+8),__ATOMIC_ACQUIRE);
    memcpy(&check,read.data,sizeof check);
    uint64_t after=__atomic_load_n((uint64_t *)(read.data+8),__ATOMIC_ACQUIRE);
    if(before!=h.sequence || after!=before || memcmp(&h,&check,sizeof h)) goto done;
    ok=1; c->lcd_sequence=h.sequence;
 done:
    if(!ok && header.data && header.capacity>=16) __atomic_store_n((uint64_t *)(header.data+8),seq+1,__ATOMIC_RELEASE);
    if(unmap(c,&read)) ok=0;
    if(unmap(c,&write)) ok=0;
    if(unmap(c,&header)) ok=0;
    pthread_mutex_unlock(&c->lcd_mutex);
    if(!ok) { display_fault(c,"LCD-copy-digest-stability-or-unmap"); return 5; }
    pthread_mutex_lock(&c->mutex); c->stats.published++; pthread_mutex_unlock(&c->mutex);
    return 0;
}
