undefined16 sub_33b27c(long a0,void *a1,void *a2)
{
  int v1; // w0
  int v2; // stack - 0x3f8 | w0 | w1 | w4
  unsigned long v3; // stack - 0x3d0 | w0
  unsigned int v4 [73]; // stack - 0x288 | stack - 0x290 | w0
  unsigned long v5; // stack - 0x338 | x0
  unsigned long v6; // stack - 0x3b8
  void *v7; // stack - 0x378 | stack - 0x398 | stack - 0x3a8 | w0 | x0
  unsigned long v8; // stack - 0x3e8 | w0 | x0
  unsigned int v9 [2]; // stack - 0x368
  unsigned long v10; // x0 | x1 | x22 | x5
  void *v11; // x0 | x22
  void *v12; // x0
  char v13 [16]; // x19 | x1:x0
  unsigned long v14; // x1 | x7 | x8
  long v15; // x0 | x22 | x5 | x6
  long v16; // x3 | x7
  unsigned long *v17; // x8
  unsigned long v18; // stack - 0x3c8 | x0 | x19 | x21 | x3
  unsigned long v19; // x21 | x3
  long v20; // x21
  unsigned int v21; // stack - 0x3c4 | w22
  long v22; // x0 | x22 | x24 | x26 | x28
  unsigned long v23; // stack - 0x3e0 | x0
  unsigned long v24; // stack - 0x3d8
  unsigned long v25; // stack - 0x3c8
  unsigned int v26; // stack - 0x3c0 | w1
  unsigned int v27; // stack - 0x3bc | w0
  unsigned long v28; // stack - 0x3b0
  void *v29; // stack - 0x3a8 | x0 | x22
  unsigned long v30; // stack - 0x370 | stack - 0x3a0 | w0
  void *v31; // stack - 0x398 | x0
  unsigned long v32; // stack - 0x350 | stack - 0x370 | stack - 0x38c | stack - 0x390 | w0
  unsigned long v33; // stack - 0x388
  unsigned long v34; // stack - 0x380
  void *v35; // stack - 0x350 | stack - 0x36c | stack - 0x370 | stack - 0x390 | stack - 0x3a0 | w0 | x0 | x5
  long v36; // stack - 0x35c | stack - 0x360
  void *v37; // stack - 0x358 | stack - 0x398 | x0
  long v38; // stack - 0x34c | stack - 0x350
  unsigned long v39; // stack - 0x348
  unsigned long v40; // stack - 0x330 | x0
  unsigned int v41; // stack - 0x328 | w0
  unsigned long v42; // stack - 0x320 | x0
  unsigned long v43; // stack - 0x318 | x0
  unsigned int v44; // stack - 0x310 | w0
  unsigned long v45; // stack - 0x308 | x0
  unsigned long v46; // stack - 0x300 | x0
  unsigned int v47; // stack - 0x2f8 | w0
  unsigned long v48; // stack - 0x2f0 | x0
  unsigned long v49; // stack - 0x2e8 | x0
  unsigned int v50; // stack - 0x2e0 | w0
  unsigned long v51; // stack - 0x2d8 | x0
  void *v52; // stack - 0x2d0 | x0
  unsigned int v53; // stack - 0x2c8 | w0
  long v54; // stack - 0x2c0 | x0 | x4
  long v55; // stack - 0x2b8 | x0 | x26
  unsigned int v56; // stack - 0x2b0 | stack - 0x3c8 | w0 | w26
  unsigned long v57; // stack - 0x2a8 | x0
  unsigned long v58; // stack - 0x2a0 | x0
  unsigned int v59; // stack - 0x298 | w0 | w1
  unsigned int v60; // stack - 0x288 | stack - 0x290 | w0
  int v61; // stack - 0x164 | stack - 0xcc | w3
  int v62; // stack - 0xcc | w3
  long v63; // stack - 0x8 | x0 | x1
  
  v63 = *dat_4275e8;
  v3 = 0x226102261;
  v25 = 0;
  sub_33a4e0(&v3,0x10);
  memset(v4,0,0x27c);
  v22 = *(long *)(a0 + 0x1370);
  if (v22) {
    sub_3287dc(v22);
    operator delete(v22,0x3d8);
  }
  v10 = operator new(0x3d8);
  sub_3287a8(v10,0);
  *(unsigned long *)(a0 + 0x1370) = v10;
  memset(&v5,0,0xb0);
  if (((int *)a2)[9] != 1) { // branch-flip
    if (((int *)a2)[9] != 2) {
      v18 = 0xfffffffe;
      goto label_33b72c;
    }
    if (((int *)a2)[8] != 1) { // branch-flip
      if (((int *)a2)[8]) {
        v18 = 0xffffffff;
        goto label_33b72c;
      }
      v40 = ((unsigned long *)a2)[0x13];
      v5 = ((unsigned long *)a2)[0x14];
      v41 = ((unsigned int *)a2)[0x24];
    }
    else {
      v40 = ((unsigned long *)a2)[0x13];
      v5 = ((unsigned long *)a2)[0x14];
      v41 = ((unsigned int *)a2)[0x24];
      v46 = ((unsigned long *)a2)[0x2b];
      v45 = ((unsigned long *)a2)[0x2c];
      v47 = ((unsigned int *)a2)[0x54];
    }
  }
  else {
    v40 = ((unsigned long *)a2)[0x13];
    v5 = ((unsigned long *)a2)[0x14];
    v41 = ((unsigned int *)a2)[0x24];
    v46 = ((unsigned long *)a2)[0x2b];
    v45 = ((unsigned long *)a2)[0x2c];
    v47 = ((unsigned int *)a2)[0x54];
    v43 = ((unsigned long *)a2)[0x1f];
    v42 = ((unsigned long *)a2)[0x20];
    v44 = ((unsigned int *)a2)[0x3c];
    v49 = ((unsigned long *)a2)[0x19];
    v48 = ((unsigned long *)a2)[0x1a];
    v50 = ((unsigned int *)a2)[0x30];
  }
  v55 = ((long *)a2)[0x31];
  v54 = ((long *)a2)[0x32];
  v56 = ((unsigned int *)a2)[0x60];
  v52 = ((void **)a2)[0x37];
  v51 = ((unsigned long *)a2)[0x38];
  v53 = ((unsigned int *)a2)[0x6c];
  v58 = ((unsigned long *)a2)[7];
  v57 = ((unsigned long *)a2)[8];
  v59 = ((unsigned int *)a2)[0xc];
  v60 = 0;
  memcpy(v52,((void **)a1)[0x135],((unsigned int *)a1)[0x268]);
  v53 = ((unsigned int *)a1)[0x268];
  if (*(long **)(a0 + 0x1430))
    (**(void **)(**(long **)(a0 + 0x1430) + 8))();
  v22 = v55 - v54;
  v10 = operator new(0x1860);
  sub_3481fc(v10,v55,0,10,v22,v56);
  *(unsigned long *)(a0 + 0x1430) = v10;
  v14 = ((unsigned long *)a1)[0x286];
  v1 = sub_34b2c4(v10,v14,a2) + 0xfff;
  if (v1 < 0) {
    v18 = 0xfffffffd;
    goto label_33b72c;
  }
  v22 = ((long *)a2)[0x3d];
  if (v22) { // branch-flip
    v15 = ((long *)a2)[0x3e];
    v10 = operator new(0x28);
    v2 = (v1 & 0xfffff000) - 10;
    sub_327bf4(v10,1,v22,2,v2,v22 - v15);
    *(unsigned long *)(a0 + 0x1440) = v10;
    v21 = sub_327e68(v10,a2) + 0xfff & 0xfffff000;
    v22 = *(long *)(*(long *)(a0 + 0x1430) + 0x50);
    if (v22) {
      sub_ed15c(v22,0x2044,0,v2);
      sub_ed15c(*(unsigned long *)(*(long *)(a0 + 0x1430) + 0x50),0x2044,1,v21);
    }
  }
  else {
    v22 = *(long *)(*(long *)(a0 + 0x1430) + 0x50);
    if (v22) {
      sub_ed15c(v22,0x2044,0,0);
      sub_ed15c(*(unsigned long *)(*(long *)(a0 + 0x1430) + 0x50),0x2044,1,0);
    }
    v21 = 0;
  }
  v25 = CONCAT44(v21,v1) & 0xfffffffffffff000;
  v3 = 0x224142261;
  v56 = v1 & 0xfffff000;
  sub_33a4e0(&v3,0x10);
  if (((int *)a2)[9] != 1) { // branch-flip
    if (((int *)a2)[9] != 2) {
      v18 = 0xfffffffb;
      goto label_33b72c;
    }
    sub_32a158(((unsigned long *)a1)[0x26e],1,v4);
    if (((int *)a2)[8]) { // branch-flip
      if (((int *)a2)[8] != 1) {
        v18 = 0xfffffffc;
        goto label_33b72c;
      }
    }
    else {
      v61 = v62;
    }
    if ((v61 == 1) || (v61 == 2)) {
      v22 = *(long *)(a0 + 0x1430);
      sub_337da0(*(unsigned long *)(v22 + 0x38),0x213,0,v61); // crossjump-dupe
    }
  }
  else {
    v8 &= 0xffffffffffffff00;
    v3 = CONCAT44(((unsigned int *)&v3)[1],0xff);
    sub_33aa84(a0,a2,2,&v8,&v3);
    if ((char)v8) {
      if ((int)v3) { // branch-flip
        if ((int)v3 != 1) goto label_33b624;
        v61 = 2;
        v22 = *(long *)(a0 + 0x1430);
      }
      else {
        v61 = 1;
        v22 = *(long *)(a0 + 0x1430);
      }
      sub_337da0(*(unsigned long *)(v22 + 0x38),0x213,0,v61);
    }
  }
label_33b624:
  v59 = 0x4000;
  if (!((char *)a2)[0x41d])
    v59 = 0x1000;
  if (((int *)a2)[9] != 1) { // branch-flip
    if (((int *)a2)[9] != 2) {
      v18 = 0xfffffffa;
      goto label_33b72c;
    }
  }
  else {
    v4[0] = sub_33a6bc(a0,((unsigned short *)a2)[0x174]);
  }
  v8 = 0;
  v23 = 0;
  v24 = 0;
  v60 = v4[0];
  if (((int *)a2)[9] != 1) { // branch-flip
    if (((int *)a2)[9] != 2) {
      v18 = 0xfffffff8;
      goto label_33b72c;
    }
    v6 = 0;
    v28 = 0;
    v29 = NULL;
    v30 = 0;
    v31 = NULL;
    v32 = 0;
    v33 = 0;
    v34 = 0;
    v11 = malloc(0x3f0);
    *(void **)(a0 + 0x1420) = v11;
    v12 = malloc(0x3f0);
    v2 = ((int *)a2)[8];
    *(void **)(a0 + 0x1428) = v12;
    if (v2) { // branch-flip
      if (v2 == 1) {
        v29 = v11;
        v30 = CONCAT44(((unsigned int *)&v30)[1],0x3f0);
        v31 = v12;
        v32 = CONCAT44(((unsigned int *)&v32)[1],0x3f0);
      }
    }
    else {
      v31 = v12;
      v32 = CONCAT44(((unsigned int *)&v32)[1],0x3f0);
    }
    sub_32a89c(((unsigned long *)a1)[0x26e],1,&v6);
    if (((int *)a2)[8]) { // branch-flip
      if (((int *)a2)[8] == 1) {
        if (v29) { // branch-flip
          v7 = v29;
          *(unsigned int *)&v35 = (unsigned int)v30;
        }
        else {
          v7 = NULL;
          *(unsigned int *)&v35 = 0;
        }
        v9[0] = 0;
        v9[1] = 0;
        v36 = (unsigned long)((unsigned int *)&v36)[1] << 0x20;
        if (!v31) goto label_33b7e4;
        v37 = v31;
        v38 = CONCAT44(((unsigned int *)&v38)[1],(unsigned int)v32);
      }
    }
    else {
      if (v31) { // branch-flip
        v7 = v31;
        *(unsigned int *)&v35 = (unsigned int)v32;
      }
      else {
        v7 = NULL;
        *(unsigned int *)&v35 = 0;
      }
      v36 = (unsigned long)((unsigned int *)&v36)[1] << 0x20;
label_33b7e4:
      v9[0] = 0;
      v9[1] = 0;
      v37 = NULL;
      v38 = (unsigned long)((unsigned int *)&v38)[1] << 0x20;
    }
    v10 = *(unsigned long *)(a0 + 0x1370);
    if (sub_328e84(v10,&v5,&v7)) {
      v18 = 0xfffffff9;
      goto label_33b72c;
    }
  }
  else {
    v23 = ((unsigned long *)a2)[0x3d];
    v8 = ((unsigned long *)a2)[0x3e];
    v24 = ((unsigned int *)a2)[0x78];
    v10 = *(unsigned long *)(a0 + 0x1370);
    if (sub_329144(v10,&v5,&v8)) {
      v18 = 0xfffffff7;
      goto label_33b72c;
    }
  }
  v35 = NULL;
  v9[0] = 0;
  v9[1] = 0;
  v36 = 0;
  v37 = NULL;
  v38 = 0;
  v7 = (void *)0x7;
  v39 = 0;
  v35 = calloc(7,0x18);
  if (v35) { // branch-flip
    v18 = HEIFLib::Fin(*(unsigned long *)(a0 + 0x1370),&v7,(unsigned char)((char *)a2)[0x41d],(long)a1 + 0x1390);
    v19 = v18 & 0xffffffff;
    if ((int)v18) // branch-flip
      v18 = 0xfffffff4;
    else if (8 <= (unsigned int)v7) { // branch-flip
      v18 = 0xfffffff3;
      *(unsigned int *)(a0 + 0x10c8) = 0;
    }
    else {
      *(unsigned int *)(a0 + 0x10c8) = (unsigned int)v7;
      v22 = a0 + 0x10d0;
      do {
        v15 = v22 + 0x30;
        sub_33a628(v22);
        v22 = v15;
      } while (a0 + 0x1280 != v15);
      for (v22 = 0; (unsigned int)v22 < (unsigned int)v7; v22 = v22 + 1) {
        v15 = v22 * 0x18;
        if (6 < v9[v22]) goto label_33b950;
        v16 = a0 + v19 * 0x30;
        switch(v9[v22]) {
          case 0:
            v10 = ((unsigned long *)a2)[0x12];
            *(unsigned long *)(v16 + 0x10d0) = ((unsigned long *)a2)[0x11];
            *(unsigned long *)(v16 + 0x10d8) = v10;
            v10 = ((unsigned long *)a2)[0x14];
            *(unsigned long *)(v16 + 0x10e0) = ((unsigned long *)a2)[0x13];
            *(unsigned long *)(v16 + 0x10e8) = v10;
            v10 = ((unsigned long *)a2)[0x15];
            v14 = ((unsigned long *)a2)[0x16];
            break;
          case 1:
            v10 = ((unsigned long *)a2)[0x1e];
            *(unsigned long *)(v16 + 0x10d0) = ((unsigned long *)a2)[0x1d];
            *(unsigned long *)(v16 + 0x10d8) = v10;
            v10 = ((unsigned long *)a2)[0x20];
            *(unsigned long *)(v16 + 0x10e0) = ((unsigned long *)a2)[0x1f];
            *(unsigned long *)(v16 + 0x10e8) = v10;
            v10 = ((unsigned long *)a2)[0x21];
            v14 = ((unsigned long *)a2)[0x22];
            break;
          case 2:
            v17 = &((unsigned long *)a2)[0x29];
            goto label_33b994;
          case 3:
            v10 = ((unsigned long *)a2)[0x18];
            *(unsigned long *)(v16 + 0x10d0) = ((unsigned long *)a2)[0x17];
            *(unsigned long *)(v16 + 0x10d8) = v10;
            v10 = ((unsigned long *)a2)[0x1a];
            *(unsigned long *)(v16 + 0x10e0) = ((unsigned long *)a2)[0x19];
            *(unsigned long *)(v16 + 0x10e8) = v10;
            v10 = ((unsigned long *)a2)[0x1b];
            v14 = ((unsigned long *)a2)[0x1c];
            break;
          case 4:
            v10 = ((unsigned long *)a2)[0x30];
            *(unsigned long *)(v16 + 0x10d0) = ((unsigned long *)a2)[0x2f];
            *(unsigned long *)(v16 + 0x10d8) = v10;
            v10 = ((unsigned long *)a2)[0x32];
            *(unsigned long *)(v16 + 0x10e0) = ((unsigned long *)a2)[0x31];
            *(unsigned long *)(v16 + 0x10e8) = v10;
            v10 = ((unsigned long *)a2)[0x34];
            *(unsigned long *)(v16 + 0x10f0) = ((unsigned long *)a2)[0x33];
            *(unsigned long *)(v16 + 0x10f8) = v10;
            if (!((long *)a2)[0x3d]) goto label_33b950;
            v18 = (int)v19 + 1;
            v14 = *(unsigned long *)(v16 + 0x10e0);
            v10 = *(unsigned long *)((long)v35 + v19 * 0x18 + 8);
            v20 = a0 + (unsigned long)((int)v19 + 1) * 0x30;
            *(unsigned long *)(v16 + 0x10e8) = *(unsigned long *)((long)v35 + v15);
            *(unsigned long *)(v16 + 0x10e0) = *(unsigned long *)((long)v35 + v15 + 8);
            *(unsigned int *)(v16 + 0x10d8) = *(unsigned int *)((long)v35 + v15 + 0x10);
            *(int *)(v16 + 0x10d4) = (*(int *)(v16 + 0x10d4) - (int)v14) + (int)v10;
            v10 = ((unsigned long *)a2)[0x3c];
            *(unsigned long *)(v20 + 0x10d0) = ((unsigned long *)a2)[0x3b];
            *(unsigned long *)(v20 + 0x10d8) = v10;
            v10 = ((unsigned long *)a2)[0x3e];
            *(unsigned long *)(v20 + 0x10e0) = ((unsigned long *)a2)[0x3d];
            *(unsigned long *)(v20 + 0x10e8) = v10;
            v10 = ((unsigned long *)a2)[0x40];
            *(unsigned long *)(v20 + 0x10f0) = ((unsigned long *)a2)[0x3f];
            *(unsigned long *)(v20 + 0x10f8) = v10;
            v2 = ((int *)a2)[0x78];
            *(unsigned int *)(v20 + 0x10d4) = 0;
            *(unsigned int *)(v20 + 0x10d8) = v2 + 0xfffU & 0xfffff000;
            *(int *)(a0 + 0x10c8) = *(int *)(a0 + 0x10c8) + 1;
            goto label_33ba58;
          case 5:
            v17 = &((unsigned long *)a2)[0x35];
label_33b994:
            v10 = v17[1];
            *(unsigned long *)(v16 + 0x10d0) = *v17;
            *(unsigned long *)(v16 + 0x10d8) = v10;
            v10 = v17[3];
            *(unsigned long *)(v16 + 0x10e0) = v17[2];
            *(unsigned long *)(v16 + 0x10e8) = v10;
            v10 = v17[4];
            v14 = v17[5];
            break;
          case 6:
            v10 = ((unsigned long *)a2)[6];
            *(unsigned long *)(v16 + 0x10d0) = ((unsigned long *)a2)[5];
            *(unsigned long *)(v16 + 0x10d8) = v10;
            v10 = ((unsigned long *)a2)[8];
            *(unsigned long *)(v16 + 0x10e0) = ((unsigned long *)a2)[7];
            *(unsigned long *)(v16 + 0x10e8) = v10;
            v10 = ((unsigned long *)a2)[9];
            v14 = ((unsigned long *)a2)[10];
          
        }
        *(unsigned long *)(v16 + 0x10f0) = v10;
        *(unsigned long *)(v16 + 0x10f8) = v14;
label_33b950:
        v16 = a0 + v19 * 0x30;
        v10 = *(unsigned long *)((long)v35 + v15 + 8);
        *(unsigned long *)(v16 + 0x10e8) = *(unsigned long *)((long)v35 + v15);
        v14 = *(unsigned long *)(v16 + 0x10e0);
        *(unsigned long *)(v16 + 0x10e0) = *(unsigned long *)((long)v35 + v15 + 8);
        *(unsigned int *)(v16 + 0x10d8) = *(unsigned int *)((long)v35 + v15 + 0x10);
        *(int *)(v16 + 0x10d4) = (*(int *)(v16 + 0x10d4) - (int)v14) + (int)v10;
        v18 = v19;
label_33ba58:
        v3 = 0x1ef222261;
        v15 = a0 + v18 * 0x30;
        v25 = CONCAT44((int)*(unsigned long *)(v15 + 0x10e0),(int)v18);
        v26 = *(unsigned int *)(v15 + 0x10d8);
        v27 = *(unsigned int *)(v15 + 0x10d4);
        sub_33a4e0(&v3,0x18);
        v19 = (int)v18 + 1;
      }
      v18 = 0;
      sub_33a628(a0 + *(unsigned int *)(a0 + 0x10c8) * 0x30UL + 0x10d0);
    }
  }
  else {
    v18 = 0xfffffff6;
    *(unsigned int *)(a0 + 0x10c8) = 0;
  }
  if (v35)
    free(v35);
label_33b72c:
  if (v63 == *dat_4275e8) {
    *(unsigned long *)&v13[8] = 0;
    *(unsigned long *)v13 = v18;
    return *(unsigned __int128 *)v13;
  }
  __stack_chk_fail(); // no-return
}
