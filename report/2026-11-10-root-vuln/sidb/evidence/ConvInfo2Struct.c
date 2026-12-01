undefined16 sidb::ConvRecordInfo2RecordStructure(unsigned int a0,struct_0 *a1,unsigned long a2,struct_1 *a3)
{
  unsigned short v1; // w0 | w1
  unsigned int v2; // w2 | w22
  unsigned char v3; // tmp
  unsigned int v4; // w22
  unsigned char v5; // stack - 0x10b | w1
  char v6 [8]; // stack - 0xc0 | x2
  unsigned char v7 [2]; // stack - 0x10a | w1
  char v8 [8]; // stack - 0xb8 | x2
  unsigned long v9; // stack - 0xb0 | w0 | x0
  unsigned int v10; // stack - 0xc8 | w0
  unsigned int v11; // stack - 0x80
  unsigned int v12; // stack - 0xfc | w0 | w24
  unsigned int v13; // stack - 0x108 | w23
  unsigned short v14; // stack - 0x20 | w0
  unsigned int v15; // stack - 0xf8 | w0 | w1
  unsigned int v16; // stack - 0x104 | w0 | w23
  unsigned short v17; // stack - 0x18 | w0
  unsigned int v18; // stack - 0xf4 | w0 | w1 | w23
  unsigned int v19; // stack - 0x100 | w23 | w24
  unsigned short v20; // stack - 0x10 | w0
  unsigned char *v21; // stack - 0x60 | x0
  unsigned int v22; // stack - 0xcc | w24 | w25
  unsigned int v23; // stack - 0xdc | w0 | w25 | w3
  unsigned int v24; // stack - 0xd0 | w24 | w25
  unsigned int v25; // stack - 0xe0 | w0 | w1
  unsigned int v26; // stack - 0xd4 | w24 | w25
  unsigned int v27; // stack - 0xe4 | w1 | w2 | w3
  unsigned int v28; // stack - 0xd8 | w24 | w25 | w3
  unsigned int v29; // stack - 0xe8 | w0 | w1 | w2
  unsigned int v30; // stack - 0xec | w1 | w4
  unsigned int v31; // stack - 0xf0 | w0 | w2 | w23
  unsigned int v32; // stack - 0x88
  unsigned char v33; // w0 | w1 | w2 | w24 | w3
  char v34; // stack - 0x8b | stack - 0x8c | stack - 0x8d | stack - 0x8e | stack - 0xc5 | stack - 0xc6 | stack - 0xc7 | stack - 0xc8 | w0
  unsigned char v35; // w0 | w2
  unsigned short v36; // w0
  unsigned int v37; // stack - 0xcc | stack - 0xd0 | stack - 0xd4 | stack - 0xd8 | stack - 0xdc | stack - 0xe8 | stack - 0xec | stack - 0xf4 | stack - 0xf8 | stack - 0xfc | w0 | w1 | w2 | w22 | w24 | w25
  unsigned int v38; // w0 | w1 | w26
  unsigned long v39; // x0 | x25 | x26
  char v40 [16]; // x1:x0
  unsigned int v41; // w23 | w24
  unsigned long v42; // x23 | x24
  char *v43; // x23
  unsigned long v44; // x24 | x25
  char *v45; // x24
  unsigned long v46; // stack - 0xa8
  unsigned long v47; // stack - 0xa0
  unsigned long v48; // stack - 0x98
  unsigned long v49; // stack - 0x90
  unsigned long v50; // stack - 0x58
  unsigned long v51; // stack - 0x50
  unsigned long v52; // stack - 0x48
  unsigned long v53; // stack - 0x40
  unsigned long v54; // stack - 0x38
  unsigned long v55; // stack - 0x30
  unsigned long v56; // stack - 0x28
  char v57; // stack - 0x1e | stack - 0xe | w0
  char v58; // stack - 0x16 | w0
  char v59; // stack - 0xe | w0
  long v60; // stack - 0x8 | x1 | x2
  
  v60 = *dat_4275e8;
  v43 = a1->field_0xc;
  a3->field_0x0 = a3->field_0x0 & 0xf0;
  sidb::ConvDefStructLocalTime2SiDBUInt64(a2,v6,&v5);
  a3->field_0x18 = (v5 & 0x7f) << 1 | (SUB84(*(unsigned long *)v6,4) & 0xfff) << 0xc | a3->field_0x18 & 0xff000f01;
  a3->field_0x1c = SUB84(*(unsigned long *)v6,0);
  a3->field_0x4 = a3->field_0x4 & 1 | (unsigned short)((a1->field_0x4 >> 0x11 & 0x7f) << 1);
  a3->field_0x8 = a3->field_0x8 & 0xff | a1->field_0x8 << 8;
  v33 = sidb::ContentType2ContentTypeInternal(a1->field_0x0,a1->field_0x71c);
  a3->field_0x7 = a3->field_0x7 & 0xf0 | v33 & 0xf;
  a3->field_0x6 = a3->field_0x6 & 0x1f | (unsigned char)(a1->field_0x20 << 5);
  sidb::ConvDefStructLocalTime2SiDBUInt64(v43,v8,v7);
  a3->field_0x10 = (v7[0] & 0x7f) << 1 | (SUB84(*(unsigned long *)v8,4) & 0xfff) << 0xc | a3->field_0x10 & 0xff000f01;
  a3->field_0x14 = SUB84(*(unsigned long *)v8,0);
  v33 = a3->field_0x6 & 0xe0 | (a3->field_0x6 & 0xef | (a1->field_0x1c & 1) << 4) & 0x1f;
  a3->field_0x6 = v33;
  *(unsigned char *)&a3->field_0x4 = *(unsigned char *)&a3->field_0x4 & 0xfe | a1->field_0x24 & 1;
  a3->field_0x7 = a3->field_0x7 & 0xf | a1->field_0x25 << 4;
  v33 = v33 & 0xfc | (v33 & 0xfd | (a1->field_0x6f8 & 1) << 1) & 3;
  a3->field_0x6 = v33;
  v33 = v33 & 0xfe | a1->field_0x6f9 & 1;
  a3->field_0x6 = v33;
  *(unsigned char *)&a3->field_0x10 = *(unsigned char *)&a3->field_0x10 & 0xfe | a1->field_0x6fa & 1;
  v33 = v33 & 0xf8 | (v33 & 0xfb | (a1->field_0x721 & 1) << 2) & 7;
  a3->field_0x6 = v33;
  a3->field_0x6 = v33 & 0xf0 | (v33 & 0xf7 | (a1->field_0x722 & 1) << 3) & 0xf;
  v38 = a1->field_0x0;
  if (v38 != 4) { // branch-flip
    if (v38 == 8) {
      v15 = 0;
      v9 = 0;
      v46 = 0;
      v47 = 0;
      v48 = 0;
      v49 = 0;
      if (a1->field_0x26) {
        sidb::ConvVideoParam2MovieParamInternal(0,&a1->field_0x27[1],&v9);
        a3->field_0x40 = a1->field_0x48;
        a3->field_0x44 = a1->field_0x4c;
      }
      if (a1->field_0x94)
        sub_1ea4c4(&a1->field_0x98,&v9);
      if (a1->field_0x5c) {
        sidb::ConvVideoParam2MovieParamInternal(1,&a1->field_0x5d[3],&v9);
        a3->field_0x48 = a1->field_0x80;
        a3->field_0x4c = a1->field_0x84;
      }
      if (a1->field_0xa8) {
        v9 |= 8;
        v34 = sidb::defStruct2sidb_AudioCodec(a1->field_0xac);
        v49._0_3_ = CONCAT12(v34,(unsigned short)v49);
        v34 = sidb::defStruct2sidb_AudioBitLength(a1->field_0xb0);
        *(unsigned int *)&v49 = CONCAT13(v34,(undefined3)v49);
        v34 = sidb::defStruct2sidb_AudioSamplingRate(a1->field_0xb4);
        v49._0_5_ = CONCAT14(v34,(unsigned int)v49);
        v34 = sidb::defStruct2sidb_AudioChannel(a1->field_0xb8);
        v49._0_6_ = CONCAT15(v34,(undefined5)v49);
      }
      if ((sidb::SearchBinaryRecord(a0,&v9,0x28,&v15)) && (v39 = sidb::CreateBinaryRecord(a0,&v9,0x28,&v15), (int)v39)) goto label_210018;
      v39 = a0;
      a3->field_0x58 = v15;
      *(unsigned char *)&a3->field_0x5c = *(unsigned char *)&a3->field_0x5c & 0xe0 | (*(unsigned char *)&a3->field_0x5c & 0xef | (unsigned char)((v15 >> 0x10 & 1) << 4)) & 0x1f;
      v18 = 0;
      v31 = 0;
      v30 = 0;
      v29 = 0;
      v21 = (unsigned char *)((unsigned long)v21 & 0xffffffff00000000);
      if (a1->field_0xd0) {
        sub_1f31b0(a0,*(long *)&_ZN4sidb5gp_dbE[v39 * 8] + 0x7c4c,&a1->field_0x508,&v17,&v18,&v30,&v21);
        *(unsigned short *)a3->field_0x5f = v17;
        ((char *)&a3->field_0x60)[1] = v58;
      }
      if (a1->field_0x3e5) {
        sub_1f31b0(a0,*(long *)&_ZN4sidb5gp_dbE[v39 * 8] + 0x7c4c,&a1->field_0x54c[0x1c],&v20,&v31,&v29,(long)&v21 + 3);
        ((unsigned short *)&a3->field_0x60)[1] = v20;
        *(char *)&a3->field_0x64 = v59;
      }
      v42 = v18;
      if (v18) { // branch-flip
        v33 = a1->field_0x51f;
        v37 = v30;
      }
      else {
        v42 = v31;
        if (v31) { // branch-flip
          v33 = a1->field_0x57f;
          v37 = v29;
        }
        else {
          v33 = 0;
          v37 = 0;
        }
      }
      v1 = a3->field_0x5a;
      v41 = v42;
      a3->field_0x5a = v42;
      a3->field_0x5e = v33;
      v2 = (unsigned int)v1 | (*(unsigned char *)&a3->field_0x5c >> 5 & 1) << 0x10;
      a3->field_0x5c = (unsigned short)((v37 & 0xf) << 0xc) | (unsigned short)(((unsigned int)(v42 >> 0x10) & 1) << 5) | a3->field_0x5c & 0xfdf;
      v44 = *(unsigned long *)&_ZN4sidb5gp_dbE[v39 * 8];
      if (v2) { // branch-flip
        if (v41) { // branch-flip
          if (v41 != v2) {
            sidb::DecrementArrayBinaryRecordRefCount(a0,v44);
            sidb::IncrementArrayBinaryRecordRefCount(a0,v44,v42); // crossjump-dupe
          }
        }
        else {
          sidb::DecrementArrayBinaryRecordRefCount(a0,v44);
        }
      }
      else if (v41)
        sidb::IncrementArrayBinaryRecordRefCount(a0,v44,v42);
      v27 = 0;
      v25 = 0;
      v23 = 0;
      v28 = 0;
      v26 = 0;
      v24 = 0;
      v22 = 0;
      v10 = 0;
      if (((((a1->field_0x3e5) && (v39 = sub_1f2a78(a0,a1->field_0x3e6,&v28,&v10), (int)v39)) || ((a1->field_0x2de && (v39 = sub_1f2a78(a0,a1->field_0x2df,&v23,&v22), (int)v39)))) || ((a1->field_0x1d7 && (v39 = sub_1f2a78(a0,a1->field_0x1d8,&v25,&v24), (int)v39)))) || ((a1->field_0xd0 && (v39 = sub_1f2a78(a0,a1->field_0xd1,&v27,&v26), (int)v39)))) goto label_210018;
      a3->field_0x52 = (short)v25;
      a3->field_0x50 = (short)v27;
      a3->field_0x54 = (short)v23;
      a3->field_0x56 = (short)v28;
      v33 = (unsigned char)(v27 >> 0x10) & 1 | (unsigned char)((v25 >> 0x10 & 1) << 1) | (unsigned char)((v23 >> 0x10 & 1) << 2) | (unsigned char)((v28 >> 0x10 & 1) << 3) | *(unsigned char *)&a3->field_0x5c & 0xf0;
      *(unsigned char *)&a3->field_0x5c = v33;
      a3->field_0xc = a3->field_0xc & 0x3f;
      v35 = ((unsigned char *)&a3->field_0x6a)[1] & 0xfc | (unsigned char)a1->field_0x588 & 3;
      ((unsigned char *)&a3->field_0x6a)[1] = v35;
      v35 = v35 & 0xf0 | (v35 & 0xf3 | (unsigned char)((a1->field_0x58c & 3) << 2)) & 0xf;
      ((unsigned char *)&a3->field_0x6a)[1] = v35;
      v35 = v35 & 0xc0 | (v35 & 0xcf | (unsigned char)(a1->field_0x590 << 4) & 0x30) & 0x3f;
      ((unsigned char *)&a3->field_0x6a)[1] = v35;
      ((unsigned char *)&a3->field_0x6a)[1] = v35 & 0x3f | (unsigned char)(a1->field_0x594 << 6);
      v35 = *(unsigned char *)&a3->field_0x6c & 0xfc | (unsigned char)a1->field_0x598 & 3;
      *(unsigned char *)&a3->field_0x6c = v35;
      v35 = v35 & 0xf0 | (v35 & 0xf3 | (unsigned char)((a1->field_0x59c & 3) << 2)) & 0xf;
      *(unsigned char *)&a3->field_0x6c = v35;
      v35 = v35 & 0xc0 | (v35 & 0xcf | (unsigned char)(a1->field_0x5a0 << 4) & 0x30) & 0x3f;
      *(unsigned char *)&a3->field_0x6c = v35;
      *(unsigned char *)&a3->field_0x6c = v35 & 0x3f | (unsigned char)(a1->field_0x5a4 << 6);
      v35 = a3->field_0x6f & 0xf0 | (a3->field_0x6f & 0xf3 | (unsigned char)((a1->field_0x5a8 & 3) << 2)) & 0xf;
      a3->field_0x6f = v35;
      v35 = v35 & 0xc0 | (v35 & 0xcf | (unsigned char)((a1->field_0x5ac & 3) << 4)) & 0x3f;
      a3->field_0x6f = v35;
      v3 = ((unsigned char *)&a3->field_0x6c)[1] & 0xfc | (unsigned char)a1->field_0x5b0 & 3;
      ((unsigned char *)&a3->field_0x6c)[1] = v3;
      v3 = v3 & 0xf0 | (v3 & 0xf3 | (unsigned char)((a1->field_0x5b4 & 3) << 2)) & 0xf;
      ((unsigned char *)&a3->field_0x6c)[1] = v3;
      v3 = v3 & 0xc0 | (v3 & 0xcf | (unsigned char)(a1->field_0x5b8 << 4) & 0x30) & 0x3f;
      ((unsigned char *)&a3->field_0x6c)[1] = v3;
      ((unsigned char *)&a3->field_0x6c)[1] = v3 & 0x3f | (unsigned char)(a1->field_0x5bc << 6);
      *(unsigned char *)&a3->field_0x5c = v33 & 0x3f | (unsigned char)(a1->field_0x70c << 6);
      v33 = a3->field_0x6e & 0xfe | a1->field_0x710 & 1;
      a3->field_0x6e = v33;
      v33 = v33 & 0xfc | (v33 & 0xfd | (a1->field_0x711 & 1) << 1) & 3;
      a3->field_0x6e = v33;
      v33 = v33 & 0xf8 | (v33 & 0xfb | (a1->field_0x712 & 1) << 2) & 7;
      a3->field_0x6e = v33;
      v33 = v33 & 0xf0 | (v33 & 0xf7 | (a1->field_0x713 & 1) << 3) & 0xf;
      a3->field_0x6e = v33;
      v33 = v33 & 0xe0 | (v33 & 0xef | (a1->field_0x714 & 1) << 4) & 0x1f;
      a3->field_0x6e = v33;
      v33 = v33 & 0xc0 | (v33 & 0xdf | (a1->field_0x715 & 1) << 5) & 0x3f;
      a3->field_0x6e = v33;
      v33 = v33 & 0x80 | (v33 & 0xbf | (a1->field_0x716 & 1) << 6) & 0x7f;
      a3->field_0x6e = v33;
      a3->field_0x6e = v33 & 0x7f | a1->field_0x717 << 7;
      v33 = v35 & 0xfe | a1->field_0x718 & 1;
      a3->field_0x6f = v33;
      v33 = v33 & 0xfc | (v33 & 0xfd | (a1->field_0x719 & 1) << 1) & 3;
      a3->field_0x6f = v33;
      v33 = v33 & 0x7f | *(char *)&a1->field_0x5c0 << 7;
      a3->field_0x6f = v33;
      a3->field_0x70 = ((int *)&a1->field_0x4f0)[1];
      a3->field_0x74 = (int)a1->field_0x4f0;
      a3->field_0x78 = (int)a1->field_0x500;
      a3->field_0x7c = ((int *)&a1->field_0x4f8)[1];
      a3->field_0x80 = (int)a1->field_0x4f8;
      goto label_2107b4;
    }
    if (v38 != 1) {
      v39 = 0x407;
      goto label_210018;
    }
    if (a1->field_0x94) {
      v10 = 0;
      v9 &= 0xffffffff00000000;
      v34 = sidb::defStruct2sidb_AudioCodec(a1->field_0x98);
      v10 = CONCAT31(SUB43(v10,1),v34);
      v34 = sidb::defStruct2sidb_AudioBitLength(a1->field_0x9c);
      *(unsigned short *)&v10 = CONCAT11(v34,(char)v10);
      v34 = sidb::defStruct2sidb_AudioSamplingRate(a1->field_0xa0);
      v10._0_3_ = CONCAT12(v34,(unsigned short)v10);
      v34 = sidb::defStruct2sidb_AudioChannel(a1->field_0xa4);
      v10 = CONCAT13(v34,(undefined3)v10);
      if ((sidb::SearchBinaryRecord(a0,&v10,4,&v9)) && (v39 = sidb::CreateBinaryRecord(a0,&v10,4,&v9), (int)v39)) goto label_210018;
      *(short *)&a3->field_0x48 = v9;
      *(unsigned char *)&a3->field_0x4c = *(unsigned char *)&a3->field_0x4c & 0xe0 | (*(unsigned char *)&a3->field_0x4c & 0xef | (unsigned char)(((unsigned int)v9 >> 0x10 & 1) << 4)) & 0x1f;
    }
    v39 = a0;
    v13 = 0;
    v16 = 0;
    v19 = 0;
    v12 = 0;
    v15 = 0;
    v18 = 0;
    v11 = 0;
    if (a1->field_0xd0) { // branch-flip
      sub_1f3094(a0,*(long *)&_ZN4sidb5gp_dbE[v39 * 8] + 0x7c4c,a1->field_0x514,&v14,&v13,&v12,&v11);
      *(unsigned short *)((long)&a3->field_0x4c + 3) = v14;
label_20fb7c:
      ((char *)&a3->field_0x50)[1] = v57;
    }
    else if (a1->field_0x2de) {
      sub_1f3094(a0,*(long *)&_ZN4sidb5gp_dbE[v39 * 8] + 0x7c4c,&a1->field_0x54c[8],&v20,&v19,&v18,(long)&v11 + 1);
      *(unsigned short *)((long)&a3->field_0x4c + 3) = v20;
      v57 = v59;
      goto label_20fb7c;
    }
    if (a1->field_0x1d7) {
      sub_1f3094(a0,*(long *)&_ZN4sidb5gp_dbE[v39 * 8] + 0x7c4c,&a1->field_0x52c[8],&v17,&v16,&v15,(long)&v11 + 2);
      a3->field_0x52 = v17;
      *(char *)&a3->field_0x54 = v58;
    }
    v42 = v13;
    if (v13) { // branch-flip
      v33 = a1->field_0x52b;
      v37 = v12;
    }
    else {
      v42 = v16;
      if (v16) { // branch-flip
        v33 = a1->field_0x54b;
        v37 = v15;
      }
      else {
        v42 = v19;
        if (v19) { // branch-flip
          v33 = a1->field_0x56b;
          v37 = v18;
        }
        else {
          v33 = 0;
          v37 = 0;
        }
      }
    }
    v35 = *(unsigned char *)&a3->field_0x4c;
    v1 = ((unsigned short *)&a3->field_0x48)[1];
    v41 = v42;
    ((unsigned short *)&a3->field_0x48)[1] = (short)v42;
    ((unsigned char *)&a3->field_0x4c)[2] = v33;
    v2 = (unsigned int)v1 | (v35 >> 5 & 1) << 0x10;
    *(unsigned short *)&a3->field_0x4c = (unsigned short)((v37 & 0xf) << 0xc) | (unsigned short)(((unsigned int)(v42 >> 0x10) & 1) << 5) | *(unsigned short *)&a3->field_0x4c & 0xfdf;
    v44 = *(unsigned long *)&_ZN4sidb5gp_dbE[v39 * 8];
    if (v2) { // branch-flip
      if (v41) { // branch-flip
        if (v41 != v2) {
          sidb::DecrementArrayBinaryRecordRefCount(a0,v44);
          sidb::IncrementArrayBinaryRecordRefCount(a0,v44,v42); // crossjump-dupe
        }
      }
      else {
        sidb::DecrementArrayBinaryRecordRefCount(a0,v44);
      }
    }
    else if (v41)
      sidb::IncrementArrayBinaryRecordRefCount(a0,v44,v42);
    v43 = a1->field_0x6fb;
    v7[1] = 0;
    v31 = 0;
    v30 = 0;
    v21 = NULL;
    v50 = 0;
    v51 = 0;
    v52 = 0;
    v53 = 0;
    v54 = 0;
    v55 = 0;
    v56 = 0;
    if (memcmp(v43,&v21,0x10)) {
      if ((sidb::SearchArrayBinaryRecord(a0,3,v43,0x10,&v31,&v30)) && (v39 = sidb::CreateArrayBinaryRecord(a0,3,*(long *)&_ZN4sidb5gp_dbE[v39 * 8] + 0x7c50,v43,0x10,&v31,&v30,&v7[1]), (int)v39)) goto label_210018;
    }
    v37 = (unsigned int)a3->field_0x58 | (*(unsigned char *)&a3->field_0x5a >> 3 & 1) << 0x10;
    a3->field_0x58 = v31;
    *(unsigned char *)&a3->field_0x5a = (unsigned char)((v30 & 0xf) << 4) | (unsigned char)((v31 >> 0x10 & 1) << 3) | *(unsigned char *)&a3->field_0x5a & 7;
    if (v37) { // branch-flip
      if (v31) { // branch-flip
        if (v31 != v37) {
          sidb::DecrementArrayBinaryRecordRefCount(a0,v44);
          sidb::IncrementArrayBinaryRecordRefCount(a0,v44,v31); // crossjump-dupe
        }
      }
      else {
        sidb::DecrementArrayBinaryRecordRefCount(a0,v44);
      }
    }
    else if (v31)
      sidb::IncrementArrayBinaryRecordRefCount(a0,v44,v31);
    v29 = 0;
    v27 = 0;
    v25 = 0;
    v23 = 0;
    v28 = 0;
    v26 = 0;
    v24 = 0;
    v22 = 0;
    if (a1->field_0x3e5) { // branch-flip
      v43 = a1->field_0x3e6;
      v39 = sub_1f24dc(a0,v43,&v23,&v22);
      if ((int)v39) goto label_210018;
      v37 = v22;
    }
    else {
      v37 = 0;
      v43 = NULL;
    }
    if (a1->field_0x2de) {
      v43 = a1->field_0x2df;
      v39 = sub_1f24dc(a0,v43,&v25,&v24);
      if ((int)v39) goto label_210018;
      v37 = v24;
    }
    if (a1->field_0x1d7) {
      v43 = a1->field_0x1d8;
      v39 = sub_1f24dc(a0,v43,&v27,&v26);
      if ((int)v39) goto label_210018;
      v37 = v26;
    }
    if (a1->field_0xd0) {
      v43 = a1->field_0xd1;
      v39 = sub_1f24dc(a0,v43,&v29,&v28);
      if ((int)v39) goto label_210018;
      v37 = v28;
    }
    ((unsigned short *)&a3->field_0x40)[1] = (short)v27;
    *(short *)&a3->field_0x40 = v29;
    *(short *)&a3->field_0x44 = v25;
    ((unsigned short *)&a3->field_0x44)[1] = (short)v23;
    *(unsigned char *)&a3->field_0x4c = (unsigned char)(v29 >> 0x10) & 1 | (unsigned char)((v27 >> 0x10 & 1) << 1) | (unsigned char)((v25 >> 0x10 & 1) << 2) | (unsigned char)((v23 >> 0x10 & 1) << 3) | *(unsigned char *)&a3->field_0x4c & 0xf0;
    v33 = a3->field_0x6e;
    v35 = ((unsigned char *)&a3->field_0x5a)[1];
    if (a1->field_0xd0) { // branch-flip
      v35 = v35 & 0xfc | (unsigned char)a1->field_0x594 & 3;
      ((unsigned char *)&a3->field_0x5a)[1] = v35;
      a3->field_0x6e = v33 & 0x80 | (v33 & 0xbf | (unsigned char)((a1->field_0x594 >> 2) << 6) & 0x40) & 0x7f;
      v38 = a1->field_0x598;
label_20fe50:
      ((unsigned char *)&a3->field_0x5a)[1] = v35 & 0xf0 | (v35 & 0xf3 | (unsigned char)(v38 << 2) & 0xc) & 0xf;
    }
    else if (a1->field_0x2de) {
      v35 = v35 & 0xfc | (unsigned char)a1->field_0x59c & 3;
      ((unsigned char *)&a3->field_0x5a)[1] = v35;
      a3->field_0x6e = v33 & 0x80 | (v33 & 0xbf | (unsigned char)(((int)a1->field_0x59c >> 2) << 6) & 0x40) & 0x7f;
      v38 = a1->field_0x5a0;
      goto label_20fe50;
    }
    v33 = ((unsigned char *)&a3->field_0x5a)[1];
    v35 = a3->field_0x6e;
    v33 = v33 & 0xc0 | (v33 & 0xcf | (unsigned char)(a1->field_0x5a4 << 4) & 0x30) & 0x3f;
    ((unsigned char *)&a3->field_0x5a)[1] = v33;
    a3->field_0x6e = v35 & 0x7f | (unsigned char)((a1->field_0x5a4 >> 2) << 7);
    ((unsigned char *)&a3->field_0x5a)[1] = v33 & 0x3f | (unsigned char)(a1->field_0x5a8 << 6);
    v33 = *(unsigned char *)&a3->field_0x5c & 0xfc | (unsigned char)a1->field_0x5ac & 3;
    *(unsigned char *)&a3->field_0x5c = v33;
    if (a1->field_0xd0) { // branch-flip
      v33 = v33 & 0xf0 | (v33 & 0xf3 | (unsigned char)(a1->field_0x5b0 << 2) & 0xc) & 0xf;
      *(unsigned char *)&a3->field_0x5c = v33;
      v38 = a1->field_0x5b4;
label_20feb0:
      *(unsigned char *)&a3->field_0x5c = v33 & 0xc0 | (v33 & 0xcf | (unsigned char)(v38 << 4) & 0x30) & 0x3f;
    }
    else if (a1->field_0x2de) {
      v33 = v33 & 0xf0 | (v33 & 0xf3 | (unsigned char)(a1->field_0x5b8 << 2) & 0xc) & 0xf;
      *(unsigned char *)&a3->field_0x5c = v33;
      v38 = a1->field_0x5bc;
      goto label_20feb0;
    }
    *(unsigned char *)&a3->field_0x5c = *(unsigned char *)&a3->field_0x5c & 0x3f | (unsigned char)(a1->field_0x5c0 << 6);
    v33 = ((unsigned char *)&a3->field_0x5c)[1] & 0xfc | (unsigned char)a1->field_0x5c4 & 3;
    ((unsigned char *)&a3->field_0x5c)[1] = v33;
    v33 = v33 & 0xf0 | (v33 & 0xf3 | (unsigned char)((a1->field_0x5c8 & 3) << 2)) & 0xf;
    ((unsigned char *)&a3->field_0x5c)[1] = v33;
    if (a1->field_0xd0) { // branch-flip
      v33 = v33 & 0xc0 | (v33 & 0xcf | (unsigned char)(a1->field_0x5cc << 4) & 0x30) & 0x3f;
      ((unsigned char *)&a3->field_0x5c)[1] = v33;
      v38 = a1->field_0x5d4;
label_20fefc:
      ((unsigned char *)&a3->field_0x5c)[1] = v33 & 0x3f | (unsigned char)(v38 << 6);
    }
    else if (a1->field_0x2de) {
      v33 = v33 & 0xc0 | (v33 & 0xcf | (unsigned char)(a1->field_0x5d0 << 4) & 0x30) & 0x3f;
      ((unsigned char *)&a3->field_0x5c)[1] = v33;
      v38 = a1->field_0x5d8;
      goto label_20fefc;
    }
    v47 = 0;
    v33 = a3->field_0x5e & 0xfc | (unsigned char)a1->field_0x5dc & 3;
    a3->field_0x5e = v33;
    v33 = v33 & 0xf0 | (v33 & 0xf3 | (unsigned char)((a1->field_0x5e0 & 3) << 2)) & 0xf;
    a3->field_0x5e = v33;
    a3->field_0x5e = v33 & 0xc0 | (v33 & 0xcf | (unsigned char)(a1->field_0x5e4 << 4) & 0x30) & 0x3f;
    v48 = 0;
    v49 &= 0xffffffff00000000;
    v9 = *(unsigned long *)&a1->field_0x3e6[0x106];
    v46 = ((unsigned int *)&a1->field_0x4f0)[1];
    if ((sidb::SearchBinaryRecord(a0,&v9,0x24,&v10)) && (v39 = sidb::CreateBinaryRecord(a0,&v9,0x24,&v10), (int)v39)) goto label_210018;
    a3->field_0x6c = (short)v10;
    *(unsigned char *)&a3->field_0x4c = *(unsigned char *)&a3->field_0x4c & 0x80 | (*(unsigned char *)&a3->field_0x4c & 0xbf | (unsigned char)((v10 >> 0x10 & 1) << 6)) & 0x7f;
    if (a1->field_0xd0) { // branch-flip
      a3->field_0x60 = *(int *)&a1->field_0x4f8;
      v36 = ((unsigned short *)&a1->field_0x4f8)[2];
label_210100:
      a3->field_0x68 = v36;
    }
    else if (a1->field_0x2de) {
      a3->field_0x60 = a1->field_0x508;
      v36 = a1->field_0x50c;
      goto label_210100;
    }
    a3->field_0x64 = *(int *)&a1->field_0x500;
    a3->field_0x6a = ((unsigned short *)&a1->field_0x500)[2];
    a3->field_0x70 = a1->field_0x510;
    v33 = a3->field_0x5e & 0x80 | (a3->field_0x5e & 0xbf | (a1->field_0x71a & 1) << 6) & 0x7f;
    a3->field_0x5e = v33;
    a3->field_0x5e = v33 & 0x7f | a1->field_0x71b << 7;
    v38 = sidb::str2uint16(v43,v37 - 0x15,v37 - 0x13);
    *(unsigned short *)&a3->field_0xc = *(unsigned short *)&a3->field_0xc & 0x3f | (unsigned short)(v38 << 6);
    v39 = sidb::str2uint16(v43,v37 - 8,v37 - 5);
    ((unsigned short *)&a3->field_0xc)[1] = (unsigned short)(v39 >> 0xe) & 3 | (unsigned short)(((unsigned int)v39 & 0x3fff) << 2);
  }
  else {
    v16 = 0;
    v9 = 0;
    v46 = 0;
    v47 = 0;
    v48 = 0;
    v49 = 0;
    if (a1->field_0x26) {
      sidb::ConvVideoParam2MovieParamInternal(0,&a1->field_0x27[1],&v9);
      a3->field_0x40 = a1->field_0x48;
      a3->field_0x44 = a1->field_0x4c;
    }
    if (a1->field_0x94)
      sub_1ea4c4(&a1->field_0x98,&v9);
    if (a1->field_0x5c) {
      sidb::ConvVideoParam2MovieParamInternal(1,&a1->field_0x5d[3],&v9);
      a3->field_0x48 = a1->field_0x80;
      a3->field_0x4c = a1->field_0x84;
    }
    if (a1->field_0xa8) {
      v9 |= 8;
      v34 = sidb::defStruct2sidb_AudioCodec(a1->field_0xac);
      v49._0_3_ = CONCAT12(v34,(unsigned short)v49);
      v34 = sidb::defStruct2sidb_AudioBitLength(a1->field_0xb0);
      *(unsigned int *)&v49 = CONCAT13(v34,(undefined3)v49);
      v34 = sidb::defStruct2sidb_AudioSamplingRate(a1->field_0xb4);
      v49._0_5_ = CONCAT14(v34,(unsigned int)v49);
      v34 = sidb::defStruct2sidb_AudioChannel(a1->field_0xb8);
      v49._0_6_ = CONCAT15(v34,(undefined5)v49);
    }
    if (a1->field_0xbc) {
      v33 = a3->field_0x3d | 8;
      a3->field_0x3d = v33;
      v38 = a1->field_0xc0;
      a3->field_0x3d = v33 & 0xf | (unsigned char)(sidb::defStruct2sidb_AudioCodec(v38) << 4);
      v33 = sidb::defStruct2sidb_AudioBitLength(a1->field_0xc4);
      v33 = a3->field_0x3e & 0xf0 | v33 & 0xf;
      a3->field_0x3e = v33;
      v38 = a1->field_0xc8;
      a3->field_0x3e = v33 & 0xf | (unsigned char)(sidb::defStruct2sidb_AudioSamplingRate(v38) << 4);
      v38 = a1->field_0xcc;
      a3->field_0x3f = sidb::defStruct2sidb_AudioChannel(v38);
    }
    if ((sidb::SearchBinaryRecord(a0,&v9,0x28,&v16)) && (v39 = sidb::CreateBinaryRecord(a0,&v9,0x28,&v16), (int)v39)) goto label_210018;
    v39 = a0;
    a3->field_0x58 = v16;
    *(unsigned char *)&a3->field_0x5c = *(unsigned char *)&a3->field_0x5c & 0xe0 | (*(unsigned char *)&a3->field_0x5c & 0xef | (unsigned char)((v16 >> 0x10 & 1) << 4)) & 0x1f;
    v19 = 0;
    v12 = 0;
    v15 = 0;
    v18 = 0;
    v32 = 0;
    if (a1->field_0xd0) {
      sub_1f3094(a0,*(long *)&_ZN4sidb5gp_dbE[v39 * 8] + 0x7c4c,a1->field_0x618,&v17,&v19,&v15,&v32);
      *(unsigned short *)a3->field_0x5f = v17;
      ((char *)&a3->field_0x60)[1] = v58;
    }
    if (a1->field_0x3e5) {
      sub_1f3094(a0,*(long *)&_ZN4sidb5gp_dbE[v39 * 8] + 0x7c4c,&a1->field_0x630[0x48],&v20,&v12,&v18,(long)&v32 + 3);
      ((unsigned short *)&a3->field_0x60)[1] = v20;
      *(char *)&a3->field_0x64 = v59;
    }
    v42 = v19;
    if (v19) { // branch-flip
      v33 = a1->field_0x62f;
      v37 = v15;
    }
    else {
      v42 = v12;
      if (v12) { // branch-flip
        v33 = a1->field_0x68f;
        v37 = v18;
      }
      else {
        v33 = 0;
        v37 = 0;
      }
    }
    v1 = a3->field_0x5a;
    v41 = v42;
    a3->field_0x5a = v42;
    v2 = (unsigned int)v1 | (*(unsigned char *)&a3->field_0x5c >> 5 & 1) << 0x10;
    a3->field_0x5e = v33;
    v44 = *(unsigned long *)&_ZN4sidb5gp_dbE[v39 * 8];
    a3->field_0x5c = (unsigned short)((v37 & 0xf) << 0xc) | (unsigned short)(((unsigned int)(v42 >> 0x10) & 1) << 5) | a3->field_0x5c & 0xfdf;
    if (v2) { // branch-flip
      if (v41) { // branch-flip
        if (v41 != v2) {
          sidb::DecrementArrayBinaryRecordRefCount(a0,v44);
          sidb::IncrementArrayBinaryRecordRefCount(a0,v44,v42); // crossjump-dupe
        }
      }
      else {
        sidb::DecrementArrayBinaryRecordRefCount(a0,v44);
      }
    }
    else if (v41)
      sidb::IncrementArrayBinaryRecordRefCount(a0,v44,v42);
    v31 = 0;
    v30 = 0;
    v29 = 0;
    v27 = 0;
    v25 = 0;
    v23 = 0;
    v28 = 0;
    v26 = 0;
    v24 = 0;
    v22 = 0;
    if (a1->field_0x71c != 1) { // branch-flip
      if (a1->field_0x71c != 2) {
        v39 = 0x403;
        goto label_210018;
      }
      if (a1->field_0x3e5) { // branch-flip
        v45 = a1->field_0x3e6;
        v39 = sub_1f2878(a0,v45,0xffffffe9,v43,&v27,&v24);
        if ((int)v39) goto label_210018;
        v38 = 3;
        v37 = v24;
      }
      else {
        v38 = 0;
        v37 = 0;
        v45 = NULL;
      }
      if (a1->field_0x2de) {
        v45 = a1->field_0x2df;
        v39 = sub_1f2878(a0,v45,0xffffffe9,v43,&v29,&v26);
        if ((int)v39) goto label_210018;
        v38 = 3;
        v37 = v26;
      }
      if (a1->field_0x1d7) {
        v45 = a1->field_0x1d8;
        v39 = sub_1f2878(a0,v45,0xffffffe9,v43,&v30,&v28);
        if ((int)v39) goto label_210018;
        v38 = 3;
        v37 = v28;
      }
      if (a1->field_0xd0) {
        v45 = a1->field_0xd1;
        v39 = sub_1f2878(a0,v45,0xffffffec,v43,&v31,&v23);
        if ((int)v39) goto label_210018;
        v38 = 0;
        v37 = v23;
      }
      if (a1->field_0x3e6[0x106]) {
        v45 = &a1->field_0x3e6[0x107];
        v39 = sub_1f2878(a0,v45,0xffffffe9,v43,&v25,&v22);
        if ((int)v39) goto label_210018;
        v38 = 3;
        v37 = v22;
      }
      v4 = v37 - v38;
      v39 = sidb::str2uint16(v45,v4 + -0x14,v4 + -0x12);
      a3->field_0x85 = v39 >> 2;
      a3->field_0x84 = a3->field_0x84 & 0x3f | (unsigned char)(((unsigned int)v39 & 3) << 6);
      a3->field_0x86 = v45[(unsigned int)(v4 - 0x11)];
      *(unsigned short *)a3->field_0x87 = *(unsigned short *)&v45[(unsigned int)(v4 - 6)];
    }
    else {
      if (a1->field_0x3e5) { // branch-flip
        v45 = a1->field_0x3e6;
        v39 = sub_1f25f0(a0,v45,0xfffffff5,0xfffffff8,v43,&v27,&v24);
        if ((int)v39) goto label_210018;
        v38 = 3;
        v37 = v24;
      }
      else {
        v38 = 0;
        v37 = 0;
        v45 = NULL;
      }
      if (a1->field_0x2de) {
        v45 = a1->field_0x2df;
        v39 = sub_1f25f0(a0,v45,0xfffffff5,0xfffffff8,v43,&v29,&v26);
        if ((int)v39) goto label_210018;
        v38 = 3;
        v37 = v26;
      }
      if (a1->field_0x1d7) {
        v45 = a1->field_0x1d8;
        v39 = sub_1f25f0(a0,v45,0xfffffff5,0xfffffff8,v43,&v30,&v28);
        if ((int)v39) goto label_210018;
        v38 = 3;
        v37 = v28;
      }
      if (a1->field_0xd0) {
        v45 = a1->field_0xd1;
        v39 = sub_1f25f0(a0,v45,0xfffffff8,0xfffffffb,v43,&v31,&v23);
        if ((int)v39) goto label_210018;
        v38 = 0;
        v37 = v23;
      }
      if (a1->field_0x3e6[0x106]) {
        v45 = &a1->field_0x3e6[0x107];
        v39 = sub_1f25f0(a0,v45,0xfffffff5,0xfffffff8,v43,&v25,&v22);
        if ((int)v39) goto label_210018;
        v38 = 3;
        v37 = v22;
      }
    }
    a3->field_0x52 = (short)v30;
    a3->field_0x50 = (short)v31;
    a3->field_0x54 = (short)v29;
    a3->field_0x56 = (short)v27;
    *(unsigned char *)&a3->field_0x5c = (unsigned char)(v31 >> 0x10) & 1 | (unsigned char)((v30 >> 0x10 & 1) << 1) | (unsigned char)((v29 >> 0x10 & 1) << 2) | (unsigned char)((v27 >> 0x10 & 1) << 3) | *(unsigned char *)&a3->field_0x5c & 0xf0;
    v33 = a3->field_0x8b;
    *(short *)&a3->field_0x87[2] = v25;
    *(unsigned short *)&a3->field_0xc = *(unsigned short *)&a3->field_0xc & 0x3f;
    a3->field_0x8b = v33 & 0xfc | (v33 & 0xfd | (unsigned char)((v25 >> 0x10 & 1) << 1)) & 3;
    if (a1->field_0x71c != 1) { // branch-flip
      if (a1->field_0x71c != 2) // branch-flip
        v37 = 0;
      else {
        sub_20f8b4(&v11,v45);
        std::__cxx11::basic_string::substr(&v21,&v11,(v37 - 0x11) - v38,4);
        if (v21) { // branch-flip
          v37 = (unsigned int)*v21 - 0x41;
          if (0x1a <= (v37 & 0xff)) { // branch-flip
            v2 = (unsigned int)*v21 - 0x61;
            v37 = v2 & 0xffff;
            if (0x1a <= (v2 & 0xff))
              v37 = 0;
          }
          else {
            v37 &= 0xffff;
          }
          v10 = 0;
          __isoc99_sscanf((char *)&v21[1],"%d",&v10);
          v37 = v10 + 10000 + v37 * 1000 & 0xffff;
        }
        else {
          v37 = 0;
        }
        std::__cxx11::basic_string::_M_dispose(&v21);
        std::__cxx11::basic_string::_M_dispose(&v11);
      }
    }
    else {
      v37 = sidb::str2uint16(v45,(v37 - v38) + -8,(v37 - v38) + -5) & 0xffff;
    }
    ((unsigned short *)&a3->field_0xc)[1] = (unsigned short)(v37 >> 0xe) | (unsigned short)(v37 << 2);
    v33 = ((unsigned char *)&a3->field_0x6a)[1] & 0xfc | (unsigned char)a1->field_0x698 & 3;
    ((unsigned char *)&a3->field_0x6a)[1] = v33;
    v35 = a3->field_0x84 & 0xe0 | (a3->field_0x84 & 0xef | (unsigned char)((a1->field_0x698 >> 2 & 1U) << 4)) & 0x1f;
    a3->field_0x84 = v35;
    v3 = v33 & 0xf0 | (v33 & 0xf3 | (unsigned char)((a1->field_0x69c & 3) << 2)) & 0xf;
    ((unsigned char *)&a3->field_0x6a)[1] = v3;
    a3->field_0x84 = v35 & 0xc0 | (v35 & 0xdf | (unsigned char)(((int)a1->field_0x69c >> 2) << 5) & 0x20) & 0x3f;
    v33 = a3->field_0x8b;
    v35 = v3 & 0xc0 | (v3 & 0xcf | (unsigned char)(a1->field_0x6a0 << 4) & 0x30) & 0x3f;
    ((unsigned char *)&a3->field_0x6a)[1] = v35;
    ((unsigned char *)&a3->field_0x6a)[1] = v35 & 0x3f | (unsigned char)(a1->field_0x6a4 << 6);
    v33 = v33 & 0xf0 | (v33 & 0xf3 | (unsigned char)((a1->field_0x6a8 & 3) << 2)) & 0xf;
    a3->field_0x8b = v33;
    v35 = *(unsigned char *)&a3->field_0x6c & 0xfc | (unsigned char)a1->field_0x6ac & 3;
    *(unsigned char *)&a3->field_0x6c = v35;
    v35 = v35 & 0xf0 | (v35 & 0xf3 | (unsigned char)((a1->field_0x6b0 & 3) << 2)) & 0xf;
    *(unsigned char *)&a3->field_0x6c = v35;
    v35 = v35 & 0xc0 | (v35 & 0xcf | (unsigned char)(a1->field_0x6b4 << 4) & 0x30) & 0x3f;
    *(unsigned char *)&a3->field_0x6c = v35;
    *(unsigned char *)&a3->field_0x6c = v35 & 0x3f | (unsigned char)(a1->field_0x6b8 << 6);
    v33 = v33 & 0xc0 | (v33 & 0xcf | (unsigned char)(a1->field_0x6bc << 4) & 0x30) & 0x3f;
    a3->field_0x8b = v33;
    v35 = a3->field_0x6f & 0xf0 | (a3->field_0x6f & 0xf3 | (unsigned char)((a1->field_0x6c0 & 3) << 2)) & 0xf;
    a3->field_0x6f = v35;
    v35 = v35 & 0xc0 | (v35 & 0xcf | (unsigned char)((a1->field_0x6c4 & 3) << 4)) & 0x3f;
    a3->field_0x6f = v35;
    v3 = ((unsigned char *)&a3->field_0x6c)[1] & 0xfc | (unsigned char)a1->field_0x6c8 & 3;
    ((unsigned char *)&a3->field_0x6c)[1] = v3;
    v3 = v3 & 0xf0 | (v3 & 0xf3 | (unsigned char)((a1->field_0x6cc & 3) << 2)) & 0xf;
    ((unsigned char *)&a3->field_0x6c)[1] = v3;
    v3 = v3 & 0xc0 | (v3 & 0xcf | (unsigned char)(a1->field_0x6d0 << 4) & 0x30) & 0x3f;
    ((unsigned char *)&a3->field_0x6c)[1] = v3;
    ((unsigned char *)&a3->field_0x6c)[1] = v3 & 0x3f | (unsigned char)(a1->field_0x6d4 << 6);
    a3->field_0x8b = v33 & 0x3f | (unsigned char)(a1->field_0x6d8 << 6);
    *(unsigned char *)&a3->field_0x5c = *(unsigned char *)&a3->field_0x5c & 0x3f | (unsigned char)(a1->field_0x70c << 6);
    v33 = a3->field_0x6e & 0xfe | a1->field_0x710 & 1;
    a3->field_0x6e = v33;
    v33 = v33 & 0xfc | (v33 & 0xfd | (a1->field_0x711 & 1) << 1) & 3;
    a3->field_0x6e = v33;
    v33 = v33 & 0xf8 | (v33 & 0xfb | (a1->field_0x712 & 1) << 2) & 7;
    a3->field_0x6e = v33;
    v33 = v33 & 0xf0 | (v33 & 0xf7 | (a1->field_0x713 & 1) << 3) & 0xf;
    a3->field_0x6e = v33;
    v33 = v33 & 0xe0 | (v33 & 0xef | (a1->field_0x714 & 1) << 4) & 0x1f;
    a3->field_0x6e = v33;
    v33 = v33 & 0xc0 | (v33 & 0xdf | (a1->field_0x715 & 1) << 5) & 0x3f;
    a3->field_0x6e = v33;
    v33 = v33 & 0x80 | (v33 & 0xbf | (a1->field_0x716 & 1) << 6) & 0x7f;
    a3->field_0x6e = v33;
    a3->field_0x6e = v33 & 0x7f | a1->field_0x717 << 7;
    v33 = v35 & 0xfe | a1->field_0x718 & 1;
    a3->field_0x6f = v33;
    v33 = v33 & 0xfc | (v33 & 0xfd | (a1->field_0x719 & 1) << 1) & 3;
    a3->field_0x6f = v33;
    a3->field_0x70 = ((int *)&a1->field_0x5f8)[1];
    a3->field_0x74 = (int)a1->field_0x5f8;
    a3->field_0x78 = (int)a1->field_0x608;
    a3->field_0x7c = ((int *)&a1->field_0x600)[1];
    a3->field_0x80 = (int)a1->field_0x600;
    a3->field_0x8c = ((int *)&a1->field_0x610)[1];
    a3->field_0x90 = (int)a1->field_0x610;
label_2107b4:
    a3->field_0x6f = v33 & 0x80 | (v33 & 0xbf | (a1->field_0x720 & 1) << 6) & 0x7f;
  }
  v39 = 0;
label_210018:
  if (v60 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v40[8] = 0;
  *(unsigned long *)v40 = v39;
  return *(unsigned __int128 *)v40;
}
