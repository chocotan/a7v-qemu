#include "backend.h"
#include "../native/sony-lz77.h"
#include <stdlib.h>
#include <string.h>

int a7m5_ui_lz_decode(const struct a7m5_lz_view *v,const struct a7m5_lz_io *io,const char **reason)
{
    const char *why="lz-descriptor";
    unsigned char *input=0;
    int locked=0,rc=5;
    if(!v || !io || !io->lock || !io->unlock || !v->input || !v->input_size ||
       v->input_size>0x1000000 || v->input_size>v->input_capacity ||
       !v->width || !v->height || v->width>8192 || v->height>8192) goto done;
    unsigned bpp=v->format==1?4:v->format==7?2:v->format==8?1:0;
    size_t row=((v->width+15UL)&~15UL)*bpp,bytes=row*v->height;
    /* Keep the resource adapter bound independent of the WBI decoder's larger ceiling. */
    if(!bpp || !bytes || bytes>0x1000000) { why="lz-format-or-output-size"; goto done; }
    input=malloc(v->input_size);
    if(!input) { why="lz-input-snapshot-allocation"; goto done; }
    memcpy(input,v->input,v->input_size);
    if(sony_lz77_decode(input,v->input_size,0,bytes)) { why="lz-invalid-stream"; goto done; }
    struct a7m5_lz_image image={0};
    if(io->lock(io->user,&image)) { why="lz-original-image-lock"; goto done; }
    locked=1;
    if(!image.bits || image.stride!=row || image.width<v->width || image.height<v->height ||
       image.width>row/bpp || image.capacity<bytes ||
       (uintptr_t)image.bits>UINTPTR_MAX-bytes) { why="lz-image-dimensions-stride-or-capacity"; goto done; }
    rc=sony_lz77_decode(input,v->input_size,image.bits,bytes);
    why=rc?"lz-write-rejected":0;
done:
    if(locked && io->unlock(io->user)) { rc=5; why="lz-original-image-unlock"; }
    free(input);
    if(reason) *reason=why;
    return rc;
}
