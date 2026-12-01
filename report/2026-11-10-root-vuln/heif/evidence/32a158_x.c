int sub_32a158(unsigned long *a0,unsigned int a1,unsigned int *a2)
{
  unsigned int *v1; // stack - 0x20 | x5 | x9
  unsigned long *v2; // stack - 0x30 | x13 | x24 | x7
  unsigned long *v3; // x23 | x5
  unsigned int v4; // w3
  int v5; // w1
  unsigned int v6; // stack - 0x10
  char *v7; // x1
  unsigned long *v8; // stack - 0x28 | stack - 0x30 | x0 | x13 | x19 | x23 | x26 | x5 | x7
  unsigned int *v9; // stack - 0x18 | stack - 0x20 | x2 | x20 | x21 | x5 | x9
  unsigned int v10; // stack - 0x34 | w11
  unsigned int *v11; // x2 | x20 | x21 | x9
  unsigned long *v12; // x0 | x19 | x23 | x24 | x26 | x7
  unsigned long v13; // x0 | x2 | x24
  unsigned long v14; // x25
  unsigned long *v15; // x0 | x19 | x23 | x26 | x7
  unsigned long *v16; // x27
  int v17; // stack - 0x38 | w0
  unsigned int v18; // stack - 0xc
  long v19; // stack - 0x8 | x1
  
  v19 = *dat_4275e8;
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x29a,0x3812a7);
  sub_32b624(1,"start  ------------------------\n");
  sub_32b624(1,"HEIFLib LIB :%4d %s ",0x29c,0x3812a7);
  sub_32b624(1,"unitNo = %d\n",a1);
  v17 = sub_336f94(*a0,a1,&a0[0x41]);
  if (v17) { // branch-flip
    pthread_mutex_lock((void *)0x5096d8);
    v18 = 4;
    v5 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v5)
      _ZN3mpr3log22log_remaine_size_errorE = v5;
    v6 = 0x2ffe2261;
    sub_32865c(0 <= v5,&v6,8);
    pthread_mutex_unlock((void *)0x5096d8);
  }
  else {
    v16 = &a0[2];
    *a2 = *(unsigned int *)&a0[0x37];
    v14 = 0;
    v11 = a2;
    v15 = a0;
    do {
      v13 = v14 & 0xffffffff;
      sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2a6,0x3812a7);
      sub_32b624(1,"image[%d].num = %d\n",v14 & 0xffffffff,*(unsigned int *)&v15[0x41]);
      if (((char *)a0)[v14 + 0x1b0]) {
        if (v14 != 3) { // branch-flip
          v11[1] = *(unsigned int *)&v15[0x41];
          v10 = 0;
          v11[2] = *(unsigned int *)v16;
          v11[3] = ((unsigned int *)v16)[1];
          v8 = v15;
          v9 = v11;
          v12 = v15;
          while( true ) {
            v1 = &v9[3];
            v2 = (unsigned long *)((long)v8 + 0xc);
            v3 = (unsigned long *)((long)v12 + 0xc);
            if (*(unsigned int *)&v15[0x41] <= v10) break;
            sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2ad,0x3812a7);
            sub_32b624(1,"pOut->image[%d].num = %d\n",v13,v11[1]);
            sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2ae,0x3812a7);
            sub_32b624(1,"image[%d].offset    = %d 0x%08X\n",v13,((unsigned int *)v12)[0x83]);
            sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2af,0x3812a7);
            sub_32b624(1,"image[%d].size      = %d 0x%08X\n",v13,*(unsigned int *)&v12[0x42]);
            v10 += 1;
            *(unsigned long *)&v9[4] = *(unsigned long *)((long)v8 + 0x20c);
            v9[6] = ((unsigned int *)v8)[0x85];
            v8 = v2;
            v9 = v1;
            v12 = v3;
          }
          v11[0x1f] = *(unsigned int *)&v16[1];
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2b3,0x3812a7);
          sub_32b624(1,"image[%d] whole= %d\n",v13,*(unsigned int *)&v16[1]);
          v11[0x20] = ((unsigned int *)v16)[3];
          v11[0x21] = *(unsigned int *)&v16[2];
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2b6,0x3812a7);
          sub_32b624(1,"image[%d] oneview = %d\n",v13,*(unsigned int *)&v16[2]);
          v11[0x22] = ((unsigned int *)v16)[5];
          v11[0x23] = *(unsigned int *)&v16[0x10];
          v11[0x24] = ((unsigned int *)v16)[0x21];
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2ba,0x3812a7);
          sub_32b624(1,"image[%d] chroma = %d\n",v13,v11[0x23]);
          sub_32b624(1,"HEIFLib LIB :%4d %s ",699,0x3812a7);
          sub_32b624(1,"image[%d] color  = %d\n",v13,v11[0x24]);
          v11[0x26] = (unsigned int)((((unsigned char *)a0)[v13 * 0x88 + 0x3c] & 0xe0) != 0);
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2bd,0x3812a7);
          v4 = v11[0x26];
          v7 = "image[%d] bitDepth  = %d\n";
        }
        else {
          *(unsigned long *)&a2[0x73] = 0x100000001;
          a2[0x75] = 1;
          v10 = 0;
          v8 = (unsigned long *)&a2[0x76];
          v12 = (unsigned long *)((long)a0 + 0x35c);
          while (v10 < *(unsigned int *)&a0[0x6b]) {
            sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2c4,0x3812a7);
            v2 = (unsigned long *)((long)v12 + 0xc);
            sub_32b624(1,"pOut->image[%d].num = %d\n",3,a2[0x73]);
            sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2c5,0x3812a7);
            sub_32b624(1,"image[%d].offset    = %d 0x%08X\n",3,*(unsigned int *)v12);
            sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2c6,0x3812a7);
            sub_32b624(1,"image[%d].size      = %d 0x%08X\n",3,((unsigned int *)v12)[1]);
            v3 = (unsigned long *)((long)v8 + 0xc);
            *v8 = *v12;
            *(unsigned int *)&v8[1] = *(unsigned int *)&v12[1];
            v10 += 1;
            v8 = v3;
            v12 = v2;
          }
          a2[0x91] = *(unsigned int *)&a0[0x35];
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2ca,0x3812a7);
          sub_32b624(1,"image[%d] whole= %d\n",3,*(unsigned int *)&a0[0x35]);
          a2[0x92] = ((unsigned int *)a0)[0x6b];
          a2[0x93] = *(unsigned int *)&a0[0x35];
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2cd,0x3812a7);
          sub_32b624(1,"image[%d] oneview = %d\n",3,*(unsigned int *)&a0[0x35]);
          a2[0x94] = ((unsigned int *)a0)[0x6b];
          a2[0x95] = 99;
          a2[0x96] = 99;
          a2[0x98] = 2;
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2d2,0x3812a7);
          sub_32b624(1,"image[%d] chroma = %d\n",3,a2[0x95]);
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2d3,0x3812a7);
          sub_32b624(1,"image[%d] color  = %d\n",3,a2[0x96]);
          sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2d4,0x3812a7);
          v4 = a2[0x98];
          v7 = "image[%d] bitDepth = %d\n";
          v13 = 3;
        }
        sub_32b624(1,v7,v13,v4);
      }
      v14 += 1;
      v15 = &v15[0xe];
      v16 = &v16[0x11];
      v11 = &v11[0x26];
    } while (v14 != 4);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2db,0x3812a7);
    sub_32b624(1,"exif.offset    = %d\n",*(unsigned int *)&a0[0x79]);
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2dc,0x3812a7);
    sub_32b624(1,"exif.size      = %d\n",((unsigned int *)a0)[0xf3]);
    *(unsigned long *)&a2[0x99] = a0[0x79];
    a2[0x9b] = *(unsigned int *)&a0[0x7a];
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2de,0x3812a7);
    sub_32b624(1,"xmp.offset     = %d\n",*(unsigned int *)(unsigned long *)((long)a0 + 0x1bc));
    sub_32b624(1,"HEIFLib LIB :%4d %s ",0x2df,0x3812a7);
    sub_32b624(1,"xmp.size       = %d\n",*(unsigned int *)&a0[0x38]);
    *(unsigned long *)&a2[0x9c] = *(unsigned long *)((long)a0 + 0x1bc);
    a2[0x9e] = ((unsigned int *)a0)[0x71];
  }
  if (v19 == *dat_4275e8)
    return v17;
  __stack_chk_fail(); // no-return
}
