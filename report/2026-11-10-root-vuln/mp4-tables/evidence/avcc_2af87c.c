int sub_2af87c(unsigned short *a0,long a1,long a2,long a3,unsigned int a4,void *a5,long a6)
{
  unsigned char v1; // tmp
  long v2; // tmp
  unsigned long v3; // stack - 0xf0 | x28
  unsigned long v4; // stack - 0xe8 | x27
  unsigned int v5 [2]; // stack - 0xc8 | w0
  char v6 [8]; // stack - 0xc0
  unsigned short v7; // stack - 0x128 | w1
  unsigned int v8; // stack - 0x118 | w1
  int v9 [4]; // stack - 0x28 | w1
  int v10; // stack - 0x12c | w0
  char v11 [8]; // stack - 0xf8
  char v12; // stack - 0x70 | w0
  char v13; // stack - 0xa0 | w0
  char v14; // stack - 0x120 | w1
  unsigned long v15; // stack - 0xb0 | x2
  unsigned int v16; // stack - 0x108 | w1
  unsigned int v17; // stack - 0xe0 | w1
  unsigned int v18; // stack - 0x130 | w1
  char v19 [4]; // stack - 0x110
  int v20; // stack - 0x1a0 | w0 | w2
  int v21; // stack - 0x1a0 | w0 | w2
  long v22; // stack - 0x1a8 | x5
  char *v23; // x20 | x26
  char *v24; // x20 | x26
  long v25; // x21
  long v26; // x21
  long v27; // x23 | x27
  char *v28; // x23
  long *v29; // x26
  long *v30; // x27
  long *v31; // x28
  long v32; // x28
  long *v33; // stack - 0x1a8 | x0
  long v34; // stack - 0x1a0 | x0 | x1
  long v35; // stack - 0x190 | x0 | x28
  long v36; // stack - 0x188 | x0 | x28
  long v37; // stack - 0x180 | x0 | x28
  long v38; // stack - 0x178 | x0 | x28
  long v39; // stack - 0x170 | x0 | x28
  long v40; // stack - 0x168 | x0 | x28
  long v41; // stack - 0x160 | x0 | x28
  long v42; // stack - 0x158 | x0 | x28
  unsigned short v43; // stack - 0x126 | w1
  unsigned short v44; // stack - 0x124 | w1
  char v45; // stack - 0x11f | w1
  unsigned short v46; // stack - 0x11e | w1
  unsigned short v47; // stack - 0x11c | w1
  unsigned short v48; // stack - 0x11a | w1
  unsigned char v49; // stack - 0x114 | w1
  unsigned char v50; // stack - 0x113 | w1
  unsigned int v51; // stack - 0x10c | w1
  unsigned int v52; // stack - 0x104 | w1
  unsigned int v53; // stack - 0x100 | w1
  unsigned long v54; // stack - 0xf0 | x28
  unsigned long v55; // stack - 0xe8 | x27
  unsigned int v56; // stack - 0xdc | w1
  unsigned int v57; // stack - 0xd8 | w1
  char v58; // stack - 0xd4 | w1
  unsigned char v59; // stack - 0xd3 | w1
  unsigned int v60; // stack - 0xd0 | w1
  unsigned short v61; // stack - 0xcc | w1
  long v62; // stack - 0xb8 | x0
  unsigned long v63; // stack - 0xa8 | x3
  unsigned char v64; // stack - 0x9f | w0
  unsigned int v65; // stack - 0x9c | w0
  unsigned long v66; // stack - 0x98 | x0
  char v67; // stack - 0x90 | w0
  unsigned char v68; // stack - 0x8e | w0
  unsigned char v69; // stack - 0x8c | w0
  unsigned char v70; // stack - 0x8b | w0
  unsigned char v71; // stack - 0x8a | w0
  unsigned char v72; // stack - 0x89 | w0
  unsigned short v73; // stack - 0x88 | w0
  unsigned char v74; // stack - 0x86 | w0
  unsigned long v75; // stack - 0x80 | x0
  unsigned long v76; // stack - 0x78 | x1
  char v77; // stack - 0x6f | w0
  char v78; // stack - 0x6e | w0
  char v79; // stack - 0x6d | w0
  unsigned char v80; // stack - 0x6c | w0
  unsigned long v81; // stack - 0x68 | x0
  unsigned long v82; // stack - 0x60 | x1
  unsigned long v83; // stack - 0x50 | x0
  unsigned long v84; // stack - 0x48 | x1
  unsigned int v85; // stack - 0x40 | w0
  unsigned char v86; // stack - 0x3c | w0
  unsigned char v87; // stack - 0x3b | w0
  unsigned char v88; // stack - 0x3a | w0
  unsigned long v89; // stack - 0x38 | x0
  unsigned long v90; // stack - 0x30 | x1
  unsigned long v91; // stack - 0x18 | x2
  unsigned long v92; // stack - 0x10 | x3
  long v93; // stack - 0x8 | x1
  
  v2 = (long)a0;
  v93 = *dat_4275e8;
  v10 = 0;
  if (a0 && a1) { // branch-flip
    if (!a5) {
      v32 = 0;
      v30 = NULL;
      v22 = 0;
      v23 = NULL;
      v28 = NULL;
      v26 = 0;
      v21 = 1;
      goto label_2b040c;
    }
    v27 = 0;
    v23 = NULL;
    v25 = 0;
    v29 = NULL;
    v35 = 0;
    v36 = 0;
    v37 = 0;
    v38 = 0;
    v39 = 0;
    v40 = 0;
    v41 = 0;
    v42 = 0;
    for (v34 = 0; 7 < (unsigned long)(a3 - v34); v34 = v34 + v62) {
      v20 = sub_2ac5e4(v2,a1,v34 + a2,a3 - v34,v5);
      if (v20) goto label_2afcd0;
      if (v5[0] != 0x65736473) { // branch-flip
        if (0x65736474 <= v5[0]) { // branch-flip
          if (v5[0] != 0x73696e66) { // branch-flip
            if (0x73696e67 <= v5[0]) { // branch-flip
              if (v5[0] != 0x73726174) { // branch-flip
                if (((v5[0] == 0x75756964) && (!v36)) && (a4 == 0x76696465)) {
                  v20 = sub_2a62f4(v2,a1,v15,v63,&v10,v9);
                  if (v20) goto label_2afcd0;
                  if ((v10) && (v9[0] == 0x33444453)) {
                    v36 = (long)a5 + 0x50;
                    a0 = (long)sub_2934d4(v2,1,0x10);
                    v22 = (long)a0;
                    if (!a0) goto label_2afccc;
                    v20 = sub_29f578(v2,a1,v91,v92,0,a0);
                    if (v20) {
                      v30 = NULL;
                      goto label_2b0520;
                    }
                    ((long *)a5)[10] = v22;
                  }
                }
              }
              else if ((!v42) && (a4 == 0x736f756e)) {
                v42 = (long)a5 + 0x50;
                v20 = sub_2a4ffc(v2,a1,v15,v63,v19);
                if (v20) goto label_2afcd0;
                a0 = (unsigned int *)sub_2934d4(v2,1,4);
                if (!a0) goto label_2afccc;
                *(unsigned int *)a0 = v51;
                ((unsigned short **)a5)[10] = a0;
              }
            }
            else if (v5[0] != 0x68766343) { // branch-flip
              if (v5[0] != 0x72696e66) { // branch-flip
                if (((v5[0] == 0x66636667) && (!v41)) && (a4 == 0x736f756e)) {
                  v41 = (long)a5 + 0x48;
                  v20 = sub_2a4f1c(v2,a1,v15,v63,&v8);
                  if (v20) goto label_2afcd0;
                  a0 = (unsigned int *)sub_2934d4(v2,1,8);
                  if (!a0) goto label_2afccc;
                  *(unsigned int *)a0 = v8;
                  ((unsigned char *)a0)[4] = v49 >> 4;
                  ((unsigned char *)a0)[5] = v49 & 0xf;
                  ((unsigned char *)a0)[6] = v50 >> 6;
                  ((unsigned short **)a5)[9] = a0;
                }
              }
              else if ((!v27) && (a4 == 0x76696465)) {
                v27 = (long)a5 + 0x60;
                a0 = (long)sub_2934d4(v2,1,0x28);
                v32 = (long)a0;
                if (!a0) goto label_2afccc;
                v20 = sub_2af5dc(v2,a1,v15,v63,1,0,a0);
                if ((v20) || (v20 = sub_29f578(v2,a1,v15,v63,0,v32), v20)) {
                  v30 = NULL;
                  v22 = 0;
                  v23 = NULL;
                  v28 = NULL;
                  v21 = v20;
                  goto label_2b04fc;
                }
                ((long *)a5)[0xc] = v32;
              }
            }
            else if (!v29 && !v23) {
              if ((!v25) && (a4 == 0x76696465)) {
                v23 = &((char *)a5)[0x58];
                a0 = (char *)sub_2934d4(v2,1,0x30);
                v24 = (char *)a0;
                if (!a0) goto label_2afccc;
                v20 = sub_2a43f0(v2,a1,v15,v63,&v13);
                v26 = 0;
                v21 = v20;
                if (!v20) {
                  *v24 = v13;
                  v24[1] = v64 >> 6;
                  v24[2] = v64 >> 5 & 1;
                  v24[3] = v64 & 0x1f;
                  *(unsigned int *)&v24[4] = v65;
                  *(unsigned long *)&v24[8] = v66;
                  v24[0x10] = v67;
                  *(unsigned short *)&v24[0x12] = (unsigned short)v68;
                  v24[0x14] = v69 & 3;
                  v24[0x15] = v70 & 3;
                  v24[0x16] = v71 & 7;
                  v24[0x17] = v72 & 7;
                  *(unsigned short *)&v24[0x18] = v73;
                  v24[0x1a] = v74 >> 6;
                  v24[0x1b] = v74 >> 3 & 7;
                  v24[0x1c] = v74 >> 2 & 1;
                  v24[0x1d] = v74 & 3;
                  *(unsigned long *)&v24[0x20] = v75;
                  *(unsigned long *)&v24[0x28] = v76;
                  ((char **)a5)[0xb] = v24;
                  goto label_2afe04;
                }
                goto label_2b0504;
              }
              v23 = NULL;
              v29 = NULL; // crossjump-dupe
            }
          }
          else if ((a4 == 0x76696465 || a4 == 0x736f756e) || (a4 == 0x6d657461 || a4 == 0x73756274)) {
            if (a4 != 0x73756274) { // branch-flip
              if (0x73756275 <= a4) { // branch-flip
                if (a4 != 0x76696465) {
label_2b0000:
                  v20 = 0x10000000;
                  goto label_2afcd0;
                }
                v31 = &((long *)a5)[0xe];
                v33 = &((long *)a5)[0xd];
              }
              else if (a4 != 0x6d657461) { // branch-flip
                if (a4 != 0x736f756e) goto label_2b0000;
                v33 = &((long *)a5)[0xb];
                v31 = &((long *)a5)[0xc];
              }
              else {
                v33 = &((long *)a5)[4];
                v31 = &((long *)a5)[5];
              }
            }
            else {
              v33 = &((long *)a5)[9];
              v31 = &((long *)a5)[10];
            }
            a0 = (long *)sub_2934d4(v2,1,0x50);
            v30 = (long *)a0;
            if (!a0) {
label_2afccc:
              v20 = 0x100;
              goto label_2afcd0;
            }
            v20 = sub_2af5dc(v2,a1,v15,v63,0,a0,0);
            if ((v20) || (v20 = sub_29f578(v2,a1,v15,v63,0,&v30[4]), v20)) goto label_2b052c;
            sub_293cac(v2,v30,0x10,v6);
            a0 = *v30;
            *v30 = (long)a0 + a6;
            sub_293cac(v2,&v30[2],0x10,&v15);
            v30[9] = 0;
            a0 = v30[2];
            v30[2] = (long)a0 + a6;
            a0 = *v33;
            if (a0) { // branch-flip
              a0 = *v31;
              ((long **)a0)[9] = v30;
              a0 = *v31;
              a0 = ((unsigned short **)a0)[9];
              *v31 = (long)a0;
            }
            else {
              *v33 = (long)v30;
              *v31 = (long)v30;
            }
          }
        }
        else if (v5[0] != 0x64616333) { // branch-flip
          if (0x64616334 <= v5[0]) { // branch-flip
            if (v5[0] != 0x64647473) { // branch-flip
              if (((v5[0] == 0x64656333) && (!v40)) && (a4 == 0x736f756e)) {
                v40 = (long)a5 + 0x40;
                v20 = sub_2a4e04(v2,a1,v15,v63,&v7);
                if (v20) goto label_2afcd0;
                a0 = (unsigned short *)sub_2934d4(v2,1,0xc);
                if (!a0) goto label_2afccc;
                *(unsigned char *)&a0[1] = (unsigned char)v7 & 7;
                *a0 = v7 >> 3;
                v1 = v43 >> 8;
                ((unsigned char *)a0)[3] = v1 >> 6;
                *(unsigned char *)&a0[2] = v1 >> 1 & 0x1f;
                ((unsigned char *)a0)[5] = (unsigned char)(v43 >> 4) & 0x1f;
                ((unsigned char *)a0)[7] = (unsigned char)v43 & 1;
                *(unsigned char *)&a0[3] = (unsigned char)(v43 >> 1) & 7;
                *(unsigned char *)&a0[4] = (unsigned char)(v44 >> 9) & 0xf;
                a0[5] = v44 & 0x1ff;
                ((unsigned short **)a5)[8] = a0;
              }
            }
            else if ((!v38) && (a4 == 0x736f756e)) {
              v38 = (long)a5 + 0x30;
              v20 = sub_2a4bfc(v2,a1,v15,v63,&v17);
              if (v20) goto label_2afcd0;
              a0 = (unsigned int *)sub_2934d4(v2,1,0x18);
              if (!a0) goto label_2afccc;
              *(unsigned int *)a0 = v17;
              ((unsigned int *)a0)[1] = v56;
              ((unsigned int *)a0)[2] = v57;
              ((char *)a0)[0xc] = v58;
              ((unsigned char *)a0)[0xd] = v59 >> 6;
              ((unsigned char *)a0)[0xe] = v59 >> 1 & 0x1f;
              ((unsigned char *)a0)[0xf] = v59 & 1;
              ((unsigned char *)a0)[0x10] = (unsigned char)(v60 >> 0x12) & 0x3f;
              ((unsigned short *)a0)[9] = (unsigned short)(v60 >> 4) & 0x3fff;
              ((unsigned char *)a0)[0x14] = (unsigned char)(v60 >> 3) & 1;
              ((unsigned char *)a0)[0x15] = (unsigned char)v60 & 7;
              ((unsigned short *)a0)[0xb] = v61;
              ((unsigned short **)a5)[6] = a0;
            }
          }
          else if (v5[0] != 0x61766343) { // branch-flip
            if (v5[0] != 0x62747274) { // branch-flip
              if (((v5[0] == 0x33535450) && (!v35)) && (a4 == 0x47524150)) {
                v35 = (long)a5 + 0x20;
                v20 = sub_2a4574(v2,a1,v15,v63,&v14);
                if (v20) goto label_2afcd0;
                a0 = (char *)sub_2934d4(v2,1,8);
                if (!a0) goto label_2afccc;
                *(char *)a0 = v14;
                ((char *)a0)[1] = v45;
                ((unsigned short *)a0)[1] = v46;
                ((unsigned short *)a0)[2] = v47;
                ((unsigned short *)a0)[3] = v48;
                ((unsigned short **)a5)[4] = a0;
              }
            }
            else if ((!v37) && (a4 == 0x73756274)) {
              v37 = (long)a5 + 0x40;
              v20 = sub_2a4b0c(v2,a1,v15,v63,&v16);
              if (v20) goto label_2afcd0;
              a0 = (unsigned int *)sub_2934d4(v2,1,0xc);
              if (!a0) goto label_2afccc;
              *(unsigned int *)a0 = v16;
              ((unsigned int *)a0)[1] = v52;
              ((unsigned int *)a0)[2] = v53;
              ((unsigned short **)a5)[8] = a0;
            }
          }
          else if (!v29 && !v25) {
            if ((v23) || (a4 != 0x76696465)) goto label_2b03d8;
            v25 = (long)a5 + 0x48;
            a0 = (char *)sub_2934d4(v2,1,0x40);
            v28 = (char *)a0;
            if (!a0) goto label_2afccc;
            v20 = sub_2a3fa8(v2,a1,v15,v63,&v12);
            if (!v20) {
              *v28 = v12;
              v28[1] = v77;
              v28[2] = v78;
              v28[3] = v79;
              v28[4] = v80 & 3;
              *(unsigned long *)&v28[8] = v81;
              *(unsigned long *)&v28[0x10] = v82;
              *(unsigned long *)&v28[0x18] = v83;
              *(unsigned long *)&v28[0x20] = v84;
              *(unsigned int *)&v28[0x28] = v85;
              v28[0x2c] = v86 & 3;
              v28[0x2d] = v87 & 7;
              v28[0x2e] = v88 & 7;
              *(unsigned long *)&v28[0x30] = v89;
              *(unsigned long *)&v28[0x38] = v90;
              ((char **)a5)[9] = v28;
              goto label_2afe04;
            }
            v32 = 0;
            v30 = NULL;
            v22 = 0;
            v21 = v20;
            goto label_2b04fc;
          }
        }
        else if ((!v39) && (a4 == 0x736f756e)) {
          v39 = (long)a5 + 0x38;
          v20 = sub_2a4d1c(v2,a1,v15,v63,&v18);
          if (v20) goto label_2afcd0;
          a0 = (unsigned char *)sub_2934d4(v2,1,6);
          if (!a0) goto label_2afccc;
          *(unsigned char *)a0 = (unsigned char)(v18 >> 0x16) & 3;
          ((unsigned char *)a0)[1] = (unsigned char)(v18 >> 0x11) & 0x1f;
          ((unsigned char *)a0)[2] = (unsigned char)(v18 >> 0xe) & 7;
          ((unsigned char *)a0)[3] = (unsigned char)(v18 >> 0xb) & 7;
          ((unsigned char *)a0)[4] = (unsigned char)(v18 >> 10) & 1;
          ((unsigned char *)a0)[5] = (unsigned char)(v18 >> 5) & 0x1f;
          ((unsigned short **)a5)[7] = a0;
        }
      }
      else if (!v29 && !v25) {
        if (!v23) {
          if (a4 != 0x76696465 && a4 != 0x736f756e) { // branch-flip
            if (a4 != 0x6f64736d) goto label_2b03d8;
label_2afc40:
            v29 = &((long *)a5)[2];
          }
          else {
            if (a4 != 0x76696465) {
              if (a4 <= 0x76696465) {
                if (a4 == 0x6f64736d) goto label_2afc40;
                if (a4 == 0x736f756e) {
                  v29 = &((long *)a5)[5];
                  goto label_2afc94;
                }
              }
              v32 = 0;
              v30 = NULL;
              v22 = 0;
              v28 = NULL;
              v26 = 0;
              v21 = 0x10000000;
              goto label_2b040c;
            }
            v29 = &((long *)a5)[8];
          }
label_2afc94:
          v20 = sub_2a3a20(v2,a1,v15,v63,v11);
          if (!v20) {
            v4 = v55;
            v3 = v54;
            a0 = (long)sub_2934d4(v2,1,0x28);
            v26 = (long)a0;
            if (!a0) goto label_2afccc;
            v20 = sub_2af234(v2,a1,v3,v4,a0);
            v24 = v23;
            v21 = v20;
            if (!v20) {
              v20 = sub_29f578(v2,a1,v3,v4,0,v26);
              v21 = v20;
              if (!v20) {
                *v29 = v26;
                v25 = 0;
                goto label_2af9a4;
              }
            }
label_2b0504:
            v32 = 0;
            v30 = NULL;
            v22 = 0;
            v28 = NULL;
            v23 = v24;
            goto label_2b040c;
          }
          v30 = NULL;
          v22 = 0;
          goto label_2b04e4;
        }
label_2b03d8:
        v25 = 0;
label_2afe04:
        v29 = NULL;
      }
label_2af9a4:
      ;
    }
    v20 = 0;
  }
  else {
    v20 = 1;
  }
label_2afcd0:
  v30 = NULL;
label_2b052c:
  v22 = 0;
label_2b0520:
  v23 = NULL;
label_2b04e4:
  v32 = 0;
  v28 = NULL;
  v21 = v20;
label_2b04fc:
  v26 = 0;
label_2b040c:
  sub_2a7a4c(v2,v26);
  sub_292d04(v2,v28);
  sub_292d64(v2,v22);
  sub_292e0c(v2,v23);
  sub_2a7b3c(v2,v30);
  sub_2a7c50(v2,v32);
  sub_29375c(v2,0);
  sub_29375c(v2,0);
  sub_29375c(v2,0);
  sub_29375c(v2,0);
  sub_29375c(v2,0);
  sub_29375c(v2,0);
  sub_29375c(v2,0);
  if (v93 == *dat_4275e8) {
    v20 = v21;
    return v20;
  }
  __stack_chk_fail(); // no-return
}
