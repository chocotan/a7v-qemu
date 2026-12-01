undefined16 sidb::ConvRecordStructure2RecordInfo(unsigned long a0,char a1,unsigned int a2,void *a3,struct_0 *a4)
{
  short v1; // w21 | w4
  unsigned char v2; // w0 | w26 | w3
  char v3; // w2
  char v4; // w24 | w26 | w6
  unsigned short v5; // w1
  unsigned int v6; // w0 | w2 | w21
  unsigned int v7; // w26 | w28
  unsigned int v8; // w22 | w27
  unsigned int v9; // w25 | w26 | w27
  unsigned int v10; // w26
  unsigned int v11; // stack - 0x30 | w0
  unsigned int v12; // stack - 0x38 | w0 | w1
  unsigned int v13; // w0
  unsigned long v14; // x0
  char v15 [16]; // x1:x0 | x21
  unsigned long v16; // x0 | x1
  char *v17; // stack - 0xc0 | x25 | x4
  char *v18; // x5
  unsigned long v19; // x5
  unsigned long v20; // x0 | x21
  unsigned long v21; // stack - 0x2c | x0
  long v22; // stack - 0x8 | x0 | x1
  
  v22 = *dat_4275e8;
  v17 = a4->field_0xc;
  sidb::recordInfo::clear(a4,0);
  v2 = ((unsigned char *)a3)[7];
  a4->field_0x0 = sidb::ContentTypeInternal2ContentType(v2 & 0xf);
  a4->field_0x4 = a2 | (unsigned int)(((unsigned short *)a3)[2] >> 1) << 0x11;
  a4->field_0x8 = ((unsigned int *)a3)[2] >> 8;
  sidb::ConvSiDBUInt642DefStructLocalTime((unsigned long)((unsigned int *)a3)[5] | ((unsigned long)(((unsigned int *)a3)[4] >> 0xc) & 0xfff) << 0x20,(long)((unsigned long)((unsigned char *)a3)[0x10] << 0x38) >> 0x39,v17);
  sidb::ConvSiDBUInt642DefStructLocalTime((unsigned long)((unsigned int *)a3)[7] | ((unsigned long)(((unsigned int *)a3)[6] >> 0xc) & 0xfff) << 0x20,(long)((unsigned long)((unsigned char *)a3)[0x18] << 0x38) >> 0x39,&a4->field_0x6dc[0x10]);
  sidb::ConvSiDBUInt642DefStructLocalTime((unsigned long)((unsigned int *)a3)[7] | ((unsigned long)(((unsigned int *)a3)[6] >> 0xc) & 0xfff) << 0x20,(long)((unsigned long)((unsigned char *)a3)[0x18] << 0x38) >> 0x39,&a4->field_0x6dc[4]);
  a4->field_0x1c = ((unsigned char *)a3)[6] >> 4 & 1;
  a4->field_0x20 = (unsigned int)(((unsigned char *)a3)[6] >> 5);
  a4->field_0x24 = ((unsigned char *)a3)[4] & 1;
  a4->field_0x25 = ((char *)a3)[7] >> 4;
  a4->field_0x6f8 = ((unsigned char *)a3)[6] >> 1 & 1;
  a4->field_0x6f9 = ((unsigned char *)a3)[6] & 1;
  a4->field_0x6fa = ((unsigned char *)a3)[0x10] & 1;
  a4->field_0x721 = ((unsigned char *)a3)[6] >> 2 & 1;
  a4->field_0x722 = ((unsigned char *)a3)[6] >> 3 & 1;
  v2 = ((unsigned char *)a3)[7] & 0xf;
  if (4 <= v2) { // branch-flip
    if (v2 != 4) {
label_1ee814:
      v20 = 0x406;
      goto label_1eef74;
    }
    v16 = sidb::RestorateBinaryRecord(a0,(unsigned int)((unsigned short *)a3)[0x2c] | (((unsigned char *)a3)[0x5c] >> 4 & 1) << 0x10,&v11,0x28,&v12);
    if ((!(int)v16) && (v12 == 0x28)) {
      if (v11 & 1) {
        a4->field_0x26 = 1;
        sidb::ConvMovieParamInternal2VideoParam(v16,&v11,&a4->field_0x27[1]);
        a4->field_0x48 = ((unsigned int *)a3)[0x10];
        a4->field_0x4c = ((unsigned int *)a3)[0x11];
      }
      if ((unsigned char)v11 >> 1 & 1) {
        a4->field_0x5c = 1;
        sidb::ConvMovieParamInternal2VideoParam(1,&v11,&a4->field_0x5d[3]);
        a4->field_0x80 = ((unsigned int *)a3)[0x12];
        a4->field_0x84 = ((unsigned int *)a3)[0x13];
      }
      if ((unsigned char)v11 >> 2 & 1) {
        a4->field_0x94 = 1;
        sub_1ea628(&v11,&a4->field_0x98);
      }
      if ((unsigned char)v11 >> 3 & 1) {
        a4->field_0xa8 = 1;
        sidb::ConvMovieParamInternal2AudioParam(3,&v11,&a4->field_0xa9[3]);
      }
    }
    a4->field_0x18 = 0;
    a4->field_0x1a = (unsigned short)((unsigned char *)a3)[0xe] * 0x4000 + (((unsigned short *)a3)[7] >> 2);
    v2 = ((unsigned char *)a3)[0x5c];
    v6 = (v2 & 1) << 0x10 | (unsigned int)((unsigned short *)a3)[0x28];
    v7 = (unsigned int)((unsigned short *)a3)[0x29] | (v2 >> 1 & 1) << 0x10;
    v5 = ((unsigned short *)a3)[0x2a];
    v8 = (unsigned int)((unsigned short *)a3)[0x2b] | (v2 >> 3 & 1) << 0x10;
    a4->field_0xd0 = v6 != 0;
    v9 = (unsigned int)v5 | (v2 >> 2 & 1) << 0x10;
    a4->field_0x1d7 = v7 != 0;
    a4->field_0x2de = v9 != 0;
    a4->field_0x3e5 = v8 != 0;
    if (v6) {
      v14 = sub_1ee16c(a0,(unsigned char)a1,v6,a4->field_0xd1);
      v20 = v14 & 0xffffffff;
      if ((int)v14) goto label_1eef74;
    }
    if (a4->field_0x3e5) {
      v14 = sub_1ee16c(a0,(unsigned char)a1,v8,a4->field_0x3e6);
      v20 = v14 & 0xffffffff;
      if ((int)v14) goto label_1eef74;
    }
    if (a4->field_0x1d7) {
      v14 = sub_1ee16c(a0,(unsigned char)a1,v7,a4->field_0x1d8);
      v20 = v14 & 0xffffffff;
      if ((int)v14) goto label_1eef74;
    }
    if (a4->field_0x2de) {
      v14 = sub_1ee16c(a0,(unsigned char)a1,v9,a4->field_0x2df);
      v20 = v14 & 0xffffffff;
      if ((int)v14) goto label_1eef74;
    }
    a4->field_0x588 = ((unsigned char *)a3)[0x6b] & 3;
    a4->field_0x58c = ((unsigned char *)a3)[0x6b] >> 2 & 3;
    a4->field_0x590 = ((unsigned char *)a3)[0x6b] >> 4 & 3;
    a4->field_0x594 = (unsigned int)(((unsigned char *)a3)[0x6b] >> 6);
    a4->field_0x598 = ((unsigned char *)a3)[0x6c] & 3;
    a4->field_0x59c = ((unsigned char *)a3)[0x6c] >> 2 & 3;
    a4->field_0x5a0 = ((unsigned char *)a3)[0x6c] >> 4 & 3;
    a4->field_0x5a4 = (unsigned int)(((unsigned char *)a3)[0x6c] >> 6);
    a4->field_0x5a8 = ((unsigned char *)a3)[0x6f] >> 2 & 3;
    a4->field_0x5ac = ((unsigned char *)a3)[0x6f] >> 4 & 3;
    a4->field_0x5b0 = ((unsigned char *)a3)[0x6d] & 3;
    a4->field_0x5b4 = ((unsigned char *)a3)[0x6d] >> 2 & 3;
    a4->field_0x5b8 = ((unsigned char *)a3)[0x6d] >> 4 & 3;
    a4->field_0x5bc = (unsigned int)(((unsigned char *)a3)[0x6d] >> 6);
    a4->field_0x70c = (unsigned int)(((unsigned char *)a3)[0x5c] >> 6);
    a4->field_0x710 = ((unsigned char *)a3)[0x6e] & 1;
    a4->field_0x711 = ((unsigned char *)a3)[0x6e] >> 1 & 1;
    a4->field_0x712 = ((unsigned char *)a3)[0x6e] >> 2 & 1;
    a4->field_0x713 = ((unsigned char *)a3)[0x6e] >> 3 & 1;
    a4->field_0x714 = ((unsigned char *)a3)[0x6e] >> 4 & 1;
    a4->field_0x715 = ((unsigned char *)a3)[0x6e] >> 5 & 1;
    a4->field_0x716 = ((unsigned char *)a3)[0x6e] >> 6 & 1;
    a4->field_0x717 = ((unsigned char *)a3)[0x6e] >> 7;
    a4->field_0x718 = ((unsigned char *)a3)[0x6f] & 1;
    a4->field_0x719 = ((unsigned char *)a3)[0x6f] >> 1 & 1;
    *(unsigned char *)&a4->field_0x5c0 = ((unsigned char *)a3)[0x6f] >> 7;
    a4->field_0x720 = ((unsigned char *)a3)[0x6f] >> 6 & 1;
    a4->field_0x4f0 = CONCAT44(((unsigned int *)a3)[0x1c],((unsigned int *)a3)[0x1d]);
    a4->field_0x500 = ((unsigned int *)a3)[0x1e];
    a4->field_0x4f8 = CONCAT44(((unsigned int *)a3)[0x1f],((unsigned int *)a3)[0x20]);
    v6 = (unsigned int)((unsigned short *)a3)[0x2d] | (((unsigned char *)a3)[0x5c] >> 5 & 1) << 0x10;
    if (v6) {
      if (a4->field_0xd0)
        sidb::RestorateArrayBinaryRecord(a0,2,v6,((unsigned char *)a3)[0x5d] >> 4,&a4->field_0x508,0x20);
      if (a4->field_0x3e5) {
        v2 = ((unsigned char *)a3)[0x5d];
        v17 = &a4->field_0x514[0x54];
        v19 = 0x20;
        v16 = 2;
        sidb::RestorateArrayBinaryRecord(a0,v16,v6,v2 >> 4,v17,v19); // crossjump-dupe
      }
    }
  }
  else {
    if (1 < v2) {
      v16 = sidb::RestorateBinaryRecord(a0,(unsigned int)((unsigned short *)a3)[0x2c] | (((unsigned char *)a3)[0x5c] >> 4 & 1) << 0x10,&v11,0x28,&v12);
      if ((!(int)v16) && (v12 == 0x28)) {
        if (v11 & 1) {
          a4->field_0x26 = 1;
          sidb::ConvMovieParamInternal2VideoParam(v16,&v11,&a4->field_0x27[1]);
          a4->field_0x48 = ((unsigned int *)a3)[0x10];
          a4->field_0x4c = ((unsigned int *)a3)[0x11];
        }
        if ((unsigned char)v11 >> 1 & 1) {
          a4->field_0x5c = 1;
          sidb::ConvMovieParamInternal2VideoParam(1,&v11,&a4->field_0x5d[3]);
          a4->field_0x80 = ((unsigned int *)a3)[0x12];
          a4->field_0x84 = ((unsigned int *)a3)[0x13];
        }
        if ((unsigned char)v11 >> 2 & 1) {
          a4->field_0x94 = 1;
          sub_1ea628(&v11,&a4->field_0x98);
        }
        if ((unsigned char)v11 >> 3 & 1) {
          a4->field_0xa8 = 1;
          sidb::ConvMovieParamInternal2AudioParam(3,&v11,&a4->field_0xa9[3]);
        }
      }
      a4->field_0x18 = 0;
      v1 = (unsigned short)((unsigned char *)a3)[0xe] * 0x4000 + (((unsigned short *)a3)[7] >> 2);
      a4->field_0x1a = v1;
      if (((unsigned char *)a3)[0x3d] >> 3 & 1) {
        a4->field_0xbc = 1;
        v6 = (unsigned int)(((unsigned char *)a3)[0x3d] >> 4) - 2;
        if (3 <= v6)
          v6 = 0xff;
        a4->field_0xc0 = v6;
        v6 = (((unsigned char *)a3)[0x3e] & 0xf) - 2;
        if (3 <= v6)
          v6 = 0xff;
        a4->field_0xc4 = v6;
        v2 = ((unsigned char *)a3)[0x3e];
        a4->field_0xc8 = sidb::sidb2defStruct_AudioSamplingRate(v2 >> 4);
        v6 = (unsigned int)((unsigned char *)a3)[0x3f] - 2;
        if (5 <= v6)
          v6 = 0xff;
        a4->field_0xcc = v6;
      }
      v2 = ((unsigned char *)a3)[0x5c];
      v6 = (v2 & 1) << 0x10 | (unsigned int)((unsigned short *)a3)[0x28];
      v7 = (unsigned int)((unsigned short *)a3)[0x29] | (v2 >> 1 & 1) << 0x10;
      v8 = (unsigned int)((unsigned short *)a3)[0x2b] | (v2 >> 3 & 1) << 0x10;
      v9 = (unsigned int)((unsigned short *)a3)[0x2a] | (v2 >> 2 & 1) << 0x10;
      v10 = (unsigned int)*(unsigned short *)((long)a3 + 0x89) | (((unsigned char *)a3)[0x8b] >> 1 & 1) << 0x10;
      a4->field_0xd0 = v6 != 0;
      a4->field_0x1d7 = v7 != 0;
      a4->field_0x2de = v9 != 0;
      a4->field_0x3e5 = v8 != 0;
      *(bool *)&a4->field_0x4ec = v10 != 0;
      v2 = ((unsigned char *)a3)[7] & 0xf;
      if (v2 != 2) { // branch-flip
        if (v2 != 3) goto label_1ee814;
        if (v6) {
          v14 = sub_1edf20(a0,(unsigned char)a1,v6,(unsigned short)v1,((unsigned short *)a3)[0x42] >> 6,(unsigned char)((char *)a3)[0x86],(long)a3 + 0x87,0xffffffec,v17,a4->field_0xd1);
          v20 = v14 & 0xffffffff;
          if ((int)v14) goto label_1eef74;
        }
        if (a4->field_0x3e5) {
          v14 = sub_1edf20(a0,(unsigned char)a1,v8,a4->field_0x1a,((unsigned short *)a3)[0x42] >> 6,(unsigned char)((char *)a3)[0x86],(long)a3 + 0x87,0xffffffe9,v17,a4->field_0x3e6);
          v20 = v14 & 0xffffffff;
          if ((int)v14) goto label_1eef74;
        }
        if (a4->field_0x1d7) {
          v14 = sub_1edf20(a0,(unsigned char)a1,v7,a4->field_0x1a,((unsigned short *)a3)[0x42] >> 6,(unsigned char)((char *)a3)[0x86],(long)a3 + 0x87,0xffffffe9,v17,a4->field_0x1d8);
          v20 = v14 & 0xffffffff;
          if ((int)v14) goto label_1eef74;
        }
        if (a4->field_0x2de) {
          v14 = sub_1edf20(a0,(unsigned char)a1,v9,a4->field_0x1a,((unsigned short *)a3)[0x42] >> 6,(unsigned char)((char *)a3)[0x86],(long)a3 + 0x87,0xffffffe9,v17,a4->field_0x2df);
          v20 = v14 & 0xffffffff;
          if ((int)v14) goto label_1eef74;
        }
        if (*(char *)&a4->field_0x4ec) {
          v14 = sub_1edf20(a0,(unsigned char)a1,v10,a4->field_0x1a,((unsigned short *)a3)[0x42] >> 6,(unsigned char)((char *)a3)[0x86],(long)a3 + 0x87,0xffffffe9,v17,&((char *)&a4->field_0x4ec)[1]);
          v20 = v14 & 0xffffffff;
          if ((int)v14) goto label_1eef74;
        }
        v13 = 2;
      }
      else {
        if (v6) {
          v14 = sub_1edd28(a0,(unsigned char)a1,v6,(unsigned short)v1,0xfffffff8,v17,a4->field_0xd1);
          v20 = v14 & 0xffffffff;
          if ((int)v14) goto label_1eef74;
        }
        if (a4->field_0x3e5) {
          v14 = sub_1edd28(a0,(unsigned char)a1,v8,a4->field_0x1a,0xfffffff5,v17,a4->field_0x3e6);
          v20 = v14 & 0xffffffff;
          if ((int)v14) goto label_1eef74;
        }
        if (a4->field_0x1d7) {
          v14 = sub_1edd28(a0,(unsigned char)a1,v7,a4->field_0x1a,0xfffffff5,v17,a4->field_0x1d8);
          v20 = v14 & 0xffffffff;
          if ((int)v14) goto label_1eef74;
        }
        if (a4->field_0x2de) {
          v14 = sub_1edd28(a0,(unsigned char)a1,v9,a4->field_0x1a,0xfffffff5,v17,a4->field_0x2df);
          v20 = v14 & 0xffffffff;
          if ((int)v14) goto label_1eef74;
        }
        if (*(char *)&a4->field_0x4ec) {
          v14 = sub_1edd28(a0,(unsigned char)a1,v10,a4->field_0x1a,0xfffffff5,v17,&((char *)&a4->field_0x4ec)[1]);
          v20 = v14 & 0xffffffff;
          if ((int)v14) goto label_1eef74;
        }
        v13 = 1;
      }
      a4->field_0x71c = v13;
      a4->field_0x698 = ((unsigned char *)a3)[0x6b] & 3 | (((unsigned char *)a3)[0x84] >> 4 & 1) << 2;
      a4->field_0x69c = ((unsigned char *)a3)[0x6b] >> 2 & 3 | (((unsigned char *)a3)[0x84] >> 5 & 1) << 2;
      a4->field_0x6a0 = ((unsigned char *)a3)[0x6b] >> 4 & 3;
      a4->field_0x6a4 = (unsigned int)(((unsigned char *)a3)[0x6b] >> 6);
      a4->field_0x6a8 = ((unsigned char *)a3)[0x8b] >> 2 & 3;
      a4->field_0x6ac = ((unsigned char *)a3)[0x6c] & 3;
      a4->field_0x6b0 = ((unsigned char *)a3)[0x6c] >> 2 & 3;
      a4->field_0x6b4 = ((unsigned char *)a3)[0x6c] >> 4 & 3;
      a4->field_0x6b8 = (unsigned int)(((unsigned char *)a3)[0x6c] >> 6);
      a4->field_0x6c0 = ((unsigned char *)a3)[0x6f] >> 2 & 3;
      a4->field_0x6bc = ((unsigned char *)a3)[0x8b] >> 4 & 3;
      a4->field_0x6c4 = ((unsigned char *)a3)[0x6f] >> 4 & 3;
      a4->field_0x6c8 = ((unsigned char *)a3)[0x6d] & 3;
      a4->field_0x6cc = ((unsigned char *)a3)[0x6d] >> 2 & 3;
      a4->field_0x6d0 = ((unsigned char *)a3)[0x6d] >> 4 & 3;
      a4->field_0x6d4 = (unsigned int)(((unsigned char *)a3)[0x6d] >> 6);
      a4->field_0x6d8 = (unsigned int)(((unsigned char *)a3)[0x8b] >> 6);
      a4->field_0x70c = (unsigned int)(((unsigned char *)a3)[0x5c] >> 6);
      a4->field_0x710 = ((unsigned char *)a3)[0x6e] & 1;
      a4->field_0x711 = ((unsigned char *)a3)[0x6e] >> 1 & 1;
      a4->field_0x712 = ((unsigned char *)a3)[0x6e] >> 2 & 1;
      a4->field_0x713 = ((unsigned char *)a3)[0x6e] >> 3 & 1;
      a4->field_0x714 = ((unsigned char *)a3)[0x6e] >> 4 & 1;
      a4->field_0x715 = ((unsigned char *)a3)[0x6e] >> 5 & 1;
      a4->field_0x716 = ((unsigned char *)a3)[0x6e] >> 6 & 1;
      a4->field_0x717 = ((unsigned char *)a3)[0x6e] >> 7;
      a4->field_0x718 = ((unsigned char *)a3)[0x6f] & 1;
      a4->field_0x719 = ((unsigned char *)a3)[0x6f] >> 1 & 1;
      a4->field_0x720 = ((unsigned char *)a3)[0x6f] >> 6 & 1;
      a4->field_0x5f8 = CONCAT44(((unsigned int *)a3)[0x1c],((unsigned int *)a3)[0x1d]);
      a4->field_0x608 = ((unsigned int *)a3)[0x1e];
      a4->field_0x600 = CONCAT44(((unsigned int *)a3)[0x1f],((unsigned int *)a3)[0x20]);
      a4->field_0x610 = CONCAT44(((unsigned int *)a3)[0x23],((unsigned int *)a3)[0x24]);
      v6 = (unsigned int)((unsigned short *)a3)[0x2d] | (((unsigned char *)a3)[0x5c] >> 5 & 1) << 0x10;
      if (v6) {
        if (a4->field_0xd0) {
          v2 = ((unsigned char *)a3)[0x5d];
          v4 = ((char *)a3)[0x5e];
          if (!sidb::RestorateArrayBinaryRecord(a0,2,v6,v2 >> 4,a4->field_0x618,0x20))
            sidb::RestorateUMID(a4->field_0x618,v17,(long)a3 + 0x5f,(unsigned char)v4);
        }
        if (a4->field_0x3e5) {
          v4 = ((char *)a3)[0x5e];
          v14 = sidb::RestorateArrayBinaryRecord(a0,2,v6,((unsigned char *)a3)[0x5d] >> 4,&a4->field_0x618[0x60],0x20);
          v20 = v14 & 0xffffffff;
          if (!(int)v14) {
            sidb::RestorateUMID(&a4->field_0x618[0x60],v17,(long)a3 + 0x62,(unsigned char)v4);
            goto label_1eef74;
          }
        }
      }
      goto label_1ef49c;
    }
    if (v2 != 1) goto label_1ee814;
    a4->field_0x18 = ((unsigned short *)a3)[6] >> 6;
    v1 = (unsigned short)((unsigned char *)a3)[0xe] * 0x4000 + (((unsigned short *)a3)[7] >> 2);
    a4->field_0x1a = v1;
    v2 = ((unsigned char *)a3)[0x4c];
    v6 = (v2 & 1) << 0x10 | (unsigned int)((unsigned short *)a3)[0x20];
    v7 = (unsigned int)((unsigned short *)a3)[0x21] | (v2 >> 1 & 1) << 0x10;
    v8 = (unsigned int)((unsigned short *)a3)[0x22] | (v2 >> 2 & 1) << 0x10;
    v9 = (unsigned int)((unsigned short *)a3)[0x23] | (v2 >> 3 & 1) << 0x10;
    a4->field_0xd0 = v6 != 0;
    a4->field_0x1d7 = v7 != 0;
    a4->field_0x2de = v8 != 0;
    a4->field_0x3e5 = v9 != 0;
    if (v6) {
      v14 = sub_1edc34(a0,(unsigned char)a1,v6,((unsigned short *)a3)[6] >> 6,(unsigned short)v1,a4->field_0xd1);
      v20 = v14 & 0xffffffff;
      if ((int)v14) goto label_1eef74;
    }
    if (a4->field_0x1d7) {
      v14 = sub_1edc34(a0,(unsigned char)a1,v7,((unsigned short *)a3)[6] >> 6,a4->field_0x1a,a4->field_0x1d8);
      v20 = v14 & 0xffffffff;
      if ((int)v14) goto label_1eef74;
    }
    if (a4->field_0x2de) {
      v14 = sub_1edc34(a0,(unsigned char)a1,v8,((unsigned short *)a3)[6] >> 6,a4->field_0x1a,a4->field_0x2df);
      v20 = v14 & 0xffffffff;
      if ((int)v14) goto label_1eef74;
    }
    if (a4->field_0x3e5) {
      v14 = sub_1edc34(a0,(unsigned char)a1,v9,((unsigned short *)a3)[6] >> 6,a4->field_0x1a,a4->field_0x3e6);
      v20 = v14 & 0xffffffff;
      if ((int)v14) goto label_1eef74;
      if (((a4->field_0x3e5) && (v2 = ((unsigned char *)a3)[0x4c], v5 = ((unsigned short *)a3)[0x24], !sidb::RestorateBinaryRecord(a0,(unsigned int)v5 | (v2 >> 4 & 1) << 0x10,&v12,4,&v11))) && (v11 == 4)) {
        a4->field_0x94 = 1;
        v6 = (v12 & 0xff) - 2;
        if (3 <= v6)
          v6 = 0xff;
        a4->field_0x98 = v6;
        v6 = (v12 >> 8 & 0xff) - 2;
        if (3 <= v6)
          v6 = 0xff;
        a4->field_0x9c = v6;
        v13 = sidb::sidb2defStruct_AudioSamplingRate((unsigned char)((char *)&v12)[2]);
        a4->field_0xa0 = v13;
        v6 = (v12 >> 0x18) - 2;
        if (5 <= v6)
          v6 = 0xff;
        a4->field_0xa4 = v6;
      }
    }
    v3 = a4->field_0xd0;
    if (v3) { // branch-flip
      a4->field_0x594 = ((unsigned char *)a3)[0x5b] & 3 | (((unsigned char *)a3)[0x6e] >> 6 & 1) << 2;
      a4->field_0x598 = ((unsigned char *)a3)[0x5b] >> 2 & 3;
    }
    else if (a4->field_0x2de) {
      a4->field_0x59c = ((unsigned char *)a3)[0x5b] & 3 | (((unsigned char *)a3)[0x6e] >> 6 & 1) << 2;
      a4->field_0x5a0 = ((unsigned char *)a3)[0x5b] >> 2 & 3;
    }
    a4->field_0x5a4 = ((unsigned char *)a3)[0x5b] >> 4 & 3 | (unsigned int)(((unsigned char *)a3)[0x6e] >> 7) << 2;
    a4->field_0x5a8 = (unsigned int)(((unsigned char *)a3)[0x5b] >> 6);
    a4->field_0x5ac = ((unsigned char *)a3)[0x5c] & 3;
    if (v3) { // branch-flip
      a4->field_0x5b0 = ((unsigned char *)a3)[0x5c] >> 2 & 3;
      a4->field_0x5b4 = ((unsigned char *)a3)[0x5c] >> 4 & 3;
    }
    else if (a4->field_0x2de) {
      a4->field_0x5b8 = ((unsigned char *)a3)[0x5c] >> 2 & 3;
      a4->field_0x5bc = ((unsigned char *)a3)[0x5c] >> 4 & 3;
    }
    a4->field_0x5c0 = (unsigned int)(((unsigned char *)a3)[0x5c] >> 6);
    a4->field_0x5c4 = ((unsigned char *)a3)[0x5d] & 3;
    a4->field_0x5c8 = ((unsigned char *)a3)[0x5d] >> 2 & 3;
    if (v3) { // branch-flip
      a4->field_0x5cc = ((unsigned char *)a3)[0x5d] >> 4 & 3;
      a4->field_0x5d4 = (unsigned int)(((unsigned char *)a3)[0x5d] >> 6);
    }
    else if (a4->field_0x2de) {
      a4->field_0x5d0 = ((unsigned char *)a3)[0x5d] >> 4 & 3;
      a4->field_0x5d8 = (unsigned int)(((unsigned char *)a3)[0x5d] >> 6);
    }
    a4->field_0x5dc = ((unsigned char *)a3)[0x5e] & 3;
    a4->field_0x5e0 = ((unsigned char *)a3)[0x5e] >> 2 & 3;
    a4->field_0x5e4 = ((unsigned char *)a3)[0x5e] >> 4 & 3;
    if (v3) { // branch-flip
      *(unsigned int *)&a4->field_0x4f8 = ((unsigned int *)a3)[0x18];
      ((unsigned short *)&a4->field_0x4f8)[2] = ((unsigned short *)a3)[0x34];
    }
    else if (a4->field_0x2de) {
      a4->field_0x508 = ((unsigned int *)a3)[0x18];
      a4->field_0x50c = ((unsigned short *)a3)[0x34];
    }
    *(unsigned int *)&a4->field_0x500 = ((unsigned int *)a3)[0x19];
    ((unsigned short *)&a4->field_0x500)[2] = ((unsigned short *)a3)[0x35];
    a4->field_0x510 = ((unsigned int *)a3)[0x1c];
    a4->field_0x71a = ((unsigned char *)a3)[0x5e] >> 6 & 1;
    a4->field_0x71b = ((unsigned char *)a3)[0x5e] >> 7;
    v2 = ((unsigned char *)a3)[0x4c];
    v5 = ((unsigned short *)a3)[0x36];
    if ((!sidb::RestorateBinaryRecord(a0,(unsigned int)v5 | (v2 >> 6 & 1) << 0x10,&v11,0x24,&v12)) && (v12 == 0x24)) {
      a4->field_0x4ec = v11;
      a4->field_0x4f0 = v21;
    }
    v6 = (unsigned int)((unsigned short *)a3)[0x25] | (((unsigned char *)a3)[0x4c] >> 5 & 1) << 0x10;
    if (v6) {
      if (a4->field_0xd0) { // branch-flip
        v2 = ((unsigned char *)a3)[0x4d];
        v18 = a4->field_0x514;
        v4 = ((char *)a3)[0x4e];
        sub_1ee650(a0,v17,v6,v2 >> 4,(long)a3 + 0x4f,v18,(unsigned char)v4); // crossjump-dupe
      }
      else if (a4->field_0x2de) {
        v2 = ((unsigned char *)a3)[0x4d];
        v18 = &a4->field_0x514[0x40];
        v4 = ((char *)a3)[0x4e];
        sub_1ee650(a0,v17,v6,v2 >> 4,(long)a3 + 0x4f,v18,(unsigned char)v4);
      }
      if (a4->field_0x1d7)
        sub_1ee650(a0,v17,v6,((unsigned char *)a3)[0x4d] >> 4,(long)a3 + 0x52,&a4->field_0x514[0x20],(unsigned char)((char *)a3)[0x4e]);
    }
    v2 = ((unsigned char *)a3)[0x5a];
    v17 = a4->field_0x6fb;
    v19 = 0x10;
    v16 = 3;
    v6 = (unsigned int)((unsigned short *)a3)[0x2c] | (v2 >> 3 & 1) << 0x10;
    sidb::RestorateArrayBinaryRecord(a0,v16,v6,v2 >> 4,v17,v19);
  }
label_1ef49c:
  v20 = 0;
label_1eef74:
  if (v22 == *dat_4275e8) {
    *(unsigned long *)&v15[8] = 0;
    *(unsigned long *)v15 = v20;
    return *(unsigned __int128 *)v15;
  }
  __stack_chk_fail(); // no-return
}
