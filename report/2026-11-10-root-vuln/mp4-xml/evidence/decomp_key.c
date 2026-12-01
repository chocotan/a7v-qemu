/* ==== 0x243a2c ==== */
int sub_243a2c(void *a0,unsigned long a1)
{
  char v1; // stack - 0x14 | w23
  unsigned long v2; // stack - 0x20
  int v3; // w0
  unsigned long v4; // x0
  int v5; // stack - 0x10 | w0 | w21
  unsigned int v6; // stack - 0x18
  char v7; // stack - 0x14 | w23
  int v8; // stack - 0x10 | w21
  long v9; // stack - 0x8 | x0 | x1
  
  v9 = *dat_4275e8;
  v4 = XML_ParserCreate(0,0);
  ((unsigned long *)a0)[2] = v4;
  XML_SetUserData(v4,a0);
  XML_SetElementHandler(((unsigned long *)a0)[2],sub_243b8c,sub_243ba4);
  do {
    sub_240a18(&v2,a1);
    v5 = v8;
    v1 = v7;
    if (v8) break;
    v3 = XML_Parse(((unsigned long *)a0)[2],v2,v6,(unsigned char)v7);
    if (!v3) {
      v4 = ((unsigned long *)a0)[2];
      v5 = 0xe;
      sub_240218(4,"xavcIfo_MediaProfileParserImplXmlReaderBase.cpp",0x29,XML_GetErrorCode(v4) & 0xffffffff);
      XML_ParserFree(((unsigned long *)a0)[2]);
      goto label_243ae8;
    }
  } while (!v1);
  XML_ParserFree(((unsigned long *)a0)[2]);
label_243ae8:
  if (v9 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  return v5;
}

/* ==== 0x2424e8 ==== */
unsigned int sub_2424e8(void *a0,unsigned long a1,unsigned long a2)
{
  int v1; // w0 | w3
  unsigned long v2; // x2
  
  ((unsigned long *)a0)[5] = 0;
  ((unsigned int *)a0)[0xc] = 0;
  ((unsigned long *)a0)[7] = a1;
  ((unsigned long *)a0)[8] = a2;
  sub_240a00(((unsigned long *)a0)[1],0,0,0);
  ((unsigned int *)a0)[0x12] = 0;
  ((char *)a0)[0x4c] = 0;
  v1 = sub_243a2c((long)a0 + 0x10,((unsigned long *)a0)[1]);
  ((unsigned long *)a0)[7] = 0;
  ((unsigned long *)a0)[8] = 0;
  if (v1) // branch-flip
    v2 = 0x50;
  else {
    if (((int *)a0)[10])
      return 0xe;
    v1 = ((int *)a0)[0xb];
    if (!v1)
      return 0;
    v2 = 0x59;
  }
  sub_240218(3,"xavcIfo_MediaProfileParserImplXmlReader.cpp",v2,v1);
  return 0xe;
}

/* ==== 0x242578 ==== */
unsigned int sub_242578(void *a0,long *a1)
{
  unsigned long v1; // x0
  unsigned long v2; // x2
  unsigned long v3; // x3
  
  ((unsigned long *)a0)[5] = 4;
  ((unsigned int *)a0)[0xc] = 0;
  sub_240a00(((unsigned long *)a0)[1],1);
  v1 = sub_243a2c((long)a0 + 0x10,((unsigned long *)a0)[1]);
  v3 = v1 & 0xffffffff;
  *a1 = (long)a0 + 0xf918;
  if ((int)v1) // branch-flip
    v2 = 0x6b;
  else {
    if (!((unsigned int *)a0)[0xb])
      return 0;
    v3 = ((unsigned int *)a0)[0xb];
    v2 = 0x70;
  }
  sub_240218(3,"xavcIfo_MediaProfileParserImplXmlReader.cpp",v2,v3);
  return 0xe;
}

/* ==== 0x240a18 ==== */
undefined16 sub_240a18(struct_1 *a0,struct_0 *a1)
{
  unsigned int v1; // w2 | w22
  char v2; // w0
  char v3 [8]; // stack - 0x10
  unsigned int v4; // stack - 0x14 | w24
  int v5; // w0 | w20 | w3
  int v6; // w0 | w3
  unsigned long v7; // x0
  unsigned long v8; // x2
  unsigned int v9; // w20
  unsigned int v10; // stack - 0x14 | w2 | w24
  unsigned long v11; // x25
  long v12; // stack - 0x8 | x0 | x1
  
  v12 = *dat_4275e8;
  if (a1->field_0x24) {
    a0->field_0x0 = 0;
    a0->field_0x8 = 0;
    a0->field_0xc = 1;
    a0->field_0x10 = 0;
    goto label_240a68;
  }
  v7 = sub_223a64(a1->field_0x0,0,a1->field_0x1c,v3);
  if ((int)v7) { // branch-flip
    v9 = 5;
    v11 = 0;
    sub_240218(7,"xavcIfo_MediaProfileParserImplInputFile.cpp",0x37,v7 & 0xffffffff);
    v10 = 0;
  }
  else {
    v10 = a1->field_0x8;
    if (a1->field_0x18) { // branch-flip
      v4 = 0;
      v1 = a1->field_0x20;
      if (v10 < (unsigned int)a1->field_0x20)
        v1 = v10;
      v6 = sub_223880(a1->field_0x0,a1->field_0x10,v1,&v4);
      v5 = a1->field_0x20 - v1;
      a1->field_0x1c = a1->field_0x1c + v1;
      a1->field_0x20 = v5;
      v11 = a1->field_0x10;
      v10 = v4;
      if (v1 != v4) // branch-flip
        v9 = 7;
      else {
        if (v6) {
          v8 = 0x78;
          goto label_240b34;
        }
        if (!v5) goto label_240b24;
        v9 = 0;
        a1->field_0x24 = 0;
      }
    }
    else {
      v4 = 0;
      v5 = sub_223880(a1->field_0x0,a1->field_0x10,v10,&v4);
      v11 = a1->field_0x10;
      a1->field_0x1c = a1->field_0x1c + v4;
      v9 = 0; // branch-flip
      if (v5) {
        if (v5 != 0x6f) { // branch-flip
          v8 = 0x4f;
label_240b34:
          v10 = v4;
          v9 = 6;
          sub_240218(7,"xavcIfo_MediaProfileParserImplInputFile.cpp",v8);
        }
        else {
label_240b24:
          v9 = 0;
          a1->field_0x24 = 1;
          v10 = v4;
        }
      }
      else {
        a1->field_0x24 = 0;
        v10 = v4;
      }
    }
  }
  v2 = a1->field_0x24;
  a0->field_0x0 = v11;
  a0->field_0x8 = v10;
  a0->field_0xc = v2;
  a0->field_0x10 = v9;
label_240a68:
  if (v12 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  return ZEXT816(0);
}

/* ==== 0x227a68 ==== */
unsigned long sub_227a68(long *a0,unsigned long a1,unsigned long a2,unsigned long a3)
{
  unsigned int v1; // w3
  int v2; // w0
  long *v3; // x0
  struct_0 *v4; // x0
  unsigned long v5; // x0
  void *v6; // pc | x1 | x4
  
  (**(void **)(*a0 + 0x4e0))();
  v3 = (long *)a0[1];
  if (!v3)
    return 100;
  v1 = *(unsigned int *)&a0[0x1c983];
  v6 = *(void **)(*v3 + 0x10);
  if (!(*v6)(v3,a1,a3,v1)) {
    v4 = (struct_0 *)operator new(0x10);
    a0[2] = (long)v4;
    v4->field_0x0 = 0x422b48;
    v4->field_0x8 = a0;
    v2 = (**(void **)(*a0 + 0x3d0))(a0);
    if (v2) {
      v6 = *(void **)(*a0 + 0x1c0);
      (*v6)(a0); // return-dupe
      return 100;
    }
    v5 = (**(void **)(*a0 + 0x408))(a0);
    if (!(int)v5)
      return v5;
  }
  v6 = *(void **)(*a0 + 0x1c0);
  (*v6)(a0);
  return 100;
}

/* ==== 0x22b5d0 ==== */
unsigned long sub_22b5d0(long a0,char a1,char a2)
{
  long v1; // x0
  unsigned long v2; // x0
  
  v1 = *(long *)(a0 + 0xe4c10);
  *(char *)(v1 + 8) = a1;
  *(char *)(v1 + 9) = a2;
  v2 = sub_22a0b8(v1,(unsigned char)a1,(unsigned char)a2);
  sub_22b54c(a0);
  return v2 & 0xffffffff;
}

/* ==== 0xd1038 ==== */
undefined16 mpr::ParseNrtFileFromMp4(unsigned long a0,unsigned long a1)
{
  char v1 [80]; // stack - 0x58
  char v2 [32]; // stack - 0x78
  unsigned int v3; // stack - 0x7c
  unsigned long v4; // x0 | x20
  char v5 [16]; // x1:x0 | x21
  unsigned long v6; // x0 | x21
  long v7; // stack - 0x8 | x0 | x1
  
  v7 = *dat_4275e8;
  v4 = operator new[](0x200000,0);
  v3 = 0x200000;
  sub_309a4c(v1);
  if ((Fsys_Stat(a0,v2)) || (sub_30a24c(v1,a0,v4,0x200000,&v3)))
    v6 = 0xb;
  else {
    v6 = sub_31c3a8(a1,v4,v3) & 0xffffffff;
  }
  operator delete[](v4);
  sub_309aec(v1);
  if (v7 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v5[8] = 0;
  *(unsigned long *)v5 = v6;
  return *(unsigned __int128 *)v5;
}

/* ==== 0x31c3a8 ==== */
undefined16 sub_31c3a8(void *a0,long a1,unsigned long a2)
{
  unsigned int v1; // stack - 0xc
  unsigned long v2; // x0
  char v3 [16]; // x1:x0
  long v4; // stack - 0x8 | x1 | x5
  
  v4 = *dat_4275e8;
  if (a1 && (int)a2) { // branch-flip
    v1 = 0;
    v2 = sub_3022a0(((unsigned long *)a0)[1],a1,a2,&v1,dat_4275e8,0);
  }
  else {
    v2 = 2;
  }
  *(unsigned long *)v3 = NRTERRCNV::ConvToMPR2(v2);
  if (v4 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v3[8] = 0;
  return *(unsigned __int128 *)v3;
}

/* ==== 0x306b34 ==== */
int sub_306b34(void *a0,unsigned long a1,unsigned int a2,unsigned int *a3)
{
  long v1; // x0
  unsigned long v2; // x0
  int v3; // w0 | w20
  
  v1 = XML_ParserCreate(0);
  ((long *)a0)[8] = v1;
  if (v1) { // branch-flip
    XML_SetUserData(v1,a0);
    XML_SetElementHandler(((unsigned long *)a0)[8],sub_309838,sub_309704);
    XML_SetCharacterDataHandler(((unsigned long *)a0)[8],sub_3095bc);
    v2 = ((unsigned long *)a0)[8];
    v3 = (unsigned int)(XML_Parse(v2,a1,a2,1) != 1) << 1;
    if (!((int *)a0)[0x14])
      ((unsigned int *)a0)[0x14] = 4;
    *a3 = ((unsigned int *)a0)[0x14];
    XML_ParserFree(((unsigned long *)a0)[8]);
    ((unsigned long *)a0)[8] = 0;
  }
  else {
    v3 = 5;
  }
  return v3;
}

/* ==== 0x301720 ==== */
undefined16 sub_301720(void *a0,unsigned long a1,unsigned int a2)
{
  unsigned int v1; // stack - 0xc
  unsigned long v2; // x0 | x21
  unsigned long v3; // x0
  char v4 [16]; // x1:x0 | x21
  long v5; // stack - 0x8 | x0 | x1
  
  v5 = *dat_4275e8;
  v1 = 0;
  v2 = operator new(0x1f8,0);
  sub_309094(v2,((unsigned long *)a0)[1]);
  ((unsigned long *)a0)[3] = v2;
  v3 = sub_306b34(v2,a1,a2,&v1);
  if (((long **)a0)[3])
    (**(void **)(*((long **)a0)[3] + 8))();
  sub_30b2a0(((unsigned long *)a0)[2],v1);
  if (v5 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v4[8] = 0;
  *(unsigned long *)v4 = v3 & 0xffffffff;
  return *(unsigned __int128 *)v4;
}

/* ==== 0x34c48c ==== */
int sub_34c48c(unsigned long a0,long a1,unsigned int a2,long *a3,int *a4)
{
  long v1; // stack - 0x30 | x0 | x22
  char v2 [8]; // stack - 0x20
  long v3; // x0 | x22
  int v4; // w0 | w20
  char *v5; // x26
  char *v6; // x26
  unsigned long v7; // stack - 0x28 | w0 | w1
  char v8 [7]; // stack - 0x18
  long v9; // stack - 0x8 | x0 | x1
  char v10 [9]; // stack - 0x11
  
  v9 = *dat_4275e8;
  builtin_strncpy(v2,"</rdf:Description>",0x13);
  if ((!a3 || !a4) || (!a1 || !a2)) {
    v4 = 4;
    goto label_34c504;
  }
  if (0x11 < a2) {
    *a3 = 0;
    *a4 = 0;
    v7 = 0;
    v3 = XML_ParserCreate("UTF-8",0);
    if (!v3) {
      v4 = 3;
      goto label_34c504;
    }
    v1 = v3;
    XML_SetUserData(v3,&v1);
    XML_SetElementHandler(v3,sub_34b3c4,sub_34b424);
    if (XML_Parse(v3,a1,a2,1)) { // branch-flip
label_34c60c:
      v4 = 0;
    }
    else {
      if (XML_GetErrorCode(v3) == 0x23) {
        if (((int)v7) && (!((int *)&v7)[1])) {
          a2 -= 0x13;
          v5 = (char *)(a1 + (unsigned long)a2);
          while (a2) {
            v6 = &v5[-1];
            if (!strncmp(v5,v2,0x12)) {
              v7 = CONCAT44(a2 + 0x11,(unsigned int)v7);
              v4 = 0;
              goto label_34c5d4;
            }
            a2 -= 1;
            v5 = v6;
          }
        }
        goto label_34c60c;
      }
      v4 = 3;
    }
label_34c5d4:
    XML_ParserFree(v3);
    if (v4) goto label_34c504;
    if ((unsigned int)v7 < ((unsigned int *)&v7)[1]) {
      *a3 = a1 + (v7 & 0xffffffff);
      *a4 = (((unsigned int *)&v7)[1] + 1) - (unsigned int)v7;
      goto label_34c504;
    }
  }
  v4 = 6;
label_34c504:
  if (v9 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  return v4;
}

/* ==== 0x34c64c ==== */
undefined16 sub_34c64c(void *a0,unsigned short *a1,unsigned int a2,long a3,unsigned int a4,int a5,bool a6,char a7,unsigned long *a8,unsigned long *a9)
{
  char *v1; // x0
  char *v2; // x20
  unsigned int v3; // tmp
  unsigned long *v4; // x0
  unsigned long *v5; // x20
  unsigned long *v6; // stack + 0x0 | x0 | x20 | x27 | x4
  unsigned long *v7; // stack + 0x8 | x26
  unsigned int v8; // stack - 0x14 | w0
  void *v9; // stack - 0x10
  unsigned long v10; // x0 | x1 | x3
  unsigned long v11; // x0
  char v12 [16]; // x1:x0 | x24
  unsigned int v13; // w19
  unsigned int v14; // w19 | w22
  long v15; // x19
  unsigned long v16; // x2 | x22
  unsigned int v17; // w23
  unsigned long v18; // x0 | x24
  long v19; // stack - 0x8 | x0 | x2
  
  v7 = a9;
  v6 = a8;
  v19 = *dat_4275e8;
  v8 = 0;
  v9 = NULL;
  if ((!a6) || (((long *)a0)[0x3a08])) {
    v14 = a2 & 0xffff;
    if (a5 != 1) // branch-flip
      v15 = 0;
    else {
      *a1 = 0xe1ff;
      v15 = 0x21;
      a1[1] = (unsigned short)(v14 - 2 >> 8) & 0xff | (unsigned short)((v14 - 2 & 0xff00ff) << 8);
      v14 = v14 - 0x21 & 0xffff;
      *(unsigned long *)&a1[2] = *(unsigned long *)s_384795;
      *(unsigned long *)&a1[6] = *(unsigned long *)&s_384795[8];
      *(unsigned long *)&a1[10] = CONCAT35(s_384795._21_3_,s_384795._16_5_);
      *(unsigned long *)((long)a1 + 0x19) = CONCAT53(s_384795._24_5_,s_384795._21_3_);
    }
    v16 = v14;
    if (a6) // branch-flip
      memcpy((void *)((long)a1 + v15),((void **)a0)[0x3a08],v16);
    else {
      a7 += '0';
      v13 = (int)v15; // branch-flip
      if (a3 && a4) {
        if (a4 < 0xd001) {
          v11 = sub_34c48c(a0,a3,a4,&v9,&v8);
          v18 = v11 & 0xffffffff;
          if ((int)v11) { // branch-flip
            if (a5 != 1) { // branch-flip
              if (a5) { // branch-flip
                if (a5 != 2) goto label_34c7d0;
                a0 = &((char *)a0)[0x1bfeb];
              }
              else {
                a0 = &((char *)a0)[0xdfeb];
              }
            }
            else {
              a0 = &((char *)a0)[8];
            }
            memcpy((void *)((long)a1 + v15),a0,v16);
            ((char *)a1)[v13 + 0x101] = a7;
            v4 = (unsigned long *)((long)a1 + (unsigned long)(v13 + 0x188));
            v10 = v6[1];
            v5 = (unsigned long *)((long)a1 + (unsigned long)(v13 + 0x1dd));
            *v4 = *v6;
            v4[1] = v10;
            v10 = v6[3];
            v4[2] = v6[2];
            v4[3] = v10;
            v4[4] = v6[4];
            *(unsigned long *)((long)v4 + 0x25) = *(unsigned long *)((long)v6 + 0x25);
            v10 = v7[1];
            *v5 = *v7;
            v5[1] = v10;
            v10 = v7[3];
            v5[2] = v7[2];
            v5[3] = v10;
            v5[4] = v7[4];
            *(unsigned long *)((long)v5 + 0x25) = *(unsigned long *)((long)v7 + 0x25);
            v10 = std::operator<<(dat_4283c0,"[XMP] File:");
            v10 = std::operator<<(std::operator<<(v10,"XMP.cpp"),0x37a944);
            v10 = std::operator<<(std::ostream::operator<<(v10,0x1cc),"), Func:");
            v10 = std::operator<<(std::operator<<(v10,"MakeXmp"),"(), Error : ");
            std::ostream::operator<<(std::operator<<(v10,"Extract Iptc not ER_OK. Error Code is "),v18);
          }
          else {
            if (v8 + 0x25e + v13 <= v14) {
              memcpy((void *)((long)a1 + v15),(void *)((long)a0 + 8),0x232);
              ((char *)a1)[v13 + 0x101] = a7;
              v4 = (unsigned long *)((long)a1 + (unsigned long)(v13 + 0x188));
              v10 = v6[1];
              *v4 = *v6;
              v4[1] = v10;
              v10 = v6[3];
              v4[2] = v6[2];
              v4[3] = v10;
              v4[4] = v6[4];
              *(unsigned long *)((long)v4 + 0x25) = *(unsigned long *)((long)v6 + 0x25);
              v6 = (unsigned long *)((long)a1 + (unsigned long)(v13 + 0x1dd));
              v10 = v7[1];
              *v6 = *v7;
              v6[1] = v10;
              v10 = v7[3];
              v6[2] = v7[2];
              v6[3] = v10;
              v6[4] = v7[4];
              *(unsigned long *)((long)v6 + 0x25) = *(unsigned long *)((long)v7 + 0x25);
              v14 = v13 + 0x232;
              memcpy((void *)((long)a1 + (unsigned long)v14),v9,v8);
              v6 = (unsigned long *)((long)a1 + (unsigned long)(v14 + v8 + 1));
              ((char *)a1)[v14 + v8] = 10;
              v14 = v14 + v8 + 0x19;
              v10 = *(unsigned long *)((long)a0 + 0x242);
              *v6 = *(unsigned long *)((long)a0 + 0x23a);
              v6[1] = v10;
              v6[2] = *(unsigned long *)((long)a0 + 0x24a);
              for (v17 = (a2 - 0x13) - v14; v1 = &((char *)a1)[v14], v17; v17 = v17 - 0x65) {
                if (v17 < 0x65) {
                  if (v17 != 1) { // branch-flip
                    v14 += v17;
                    memset(v1,0x20,v17 - 1);
                    ((char *)a1)[v14 - 1] = 10;
                  }
                  else {
                    v14 += 1;
                    *v1 = 10;
                  }
                  break;
                }
                memset(v1,0x20,100);
                v3 = v14 + 100;
                v14 += 0x65;
                ((char *)a1)[v3] = 10;
              }
              v2 = &((char *)a1)[v14];
              *(unsigned long *)v2 = *(unsigned long *)s_384d7f;
              *(unsigned long *)&v2[8] = CONCAT17(s_384d7f[0xf],s_384d7f._8_7_);
              *(unsigned int *)&v2[0xf] = *(unsigned int *)&s_384d7f[0xf];
              goto label_34c7d4;
            }
            if (a5 != 1) { // branch-flip
              if (a5) { // branch-flip
                if (a5 != 2) goto label_34c7d0;
                a0 = &((char *)a0)[0x1bfeb];
              }
              else {
                a0 = &((char *)a0)[0xdfeb];
              }
            }
            else {
              a0 = &((char *)a0)[8];
            }
            memcpy((void *)((long)a1 + v15),a0,v16);
            ((char *)a1)[v13 + 0x101] = a7;
            v4 = (unsigned long *)((long)a1 + (unsigned long)(v13 + 0x188));
            v10 = v6[1];
            *v4 = *v6;
            v4[1] = v10;
            v10 = v6[3];
            v4[2] = v6[2];
            v4[3] = v10;
            v4[4] = v6[4];
            *(unsigned long *)((long)v4 + 0x25) = *(unsigned long *)((long)v6 + 0x25);
            v6 = (unsigned long *)((long)a1 + (unsigned long)(v13 + 0x1dd));
            v10 = v7[1];
            *v6 = *v7;
            v6[1] = v10;
            v10 = v7[3];
            v6[2] = v7[2];
            v6[3] = v10;
            v6[4] = v7[4];
            *(unsigned long *)((long)v6 + 0x25) = *(unsigned long *)((long)v7 + 0x25);
            v10 = std::operator<<(std::operator<<(dat_4283c0,"[XMP] File:"),"XMP.cpp");
            v10 = std::ostream::operator<<(std::operator<<(v10,0x37a944),0x1e5);
            v10 = std::operator<<(std::operator<<(v10,"), Func:"),"MakeXmp");
            v10 = std::operator<<(std::operator<<(v10,"(), Error : "),"Out Data too big. Header(");
            v10 = std::operator<<(std::ostream::_M_insert(v10,v15),"), XMP(");
            v10 = std::operator<<(std::ostream::_M_insert(v10,0x25d),"), IPTC(");
            v10 = std::operator<<(std::ostream::_M_insert(v10,v8),"), XMP size(");
            std::operator<<(std::ostream::_M_insert(v10,v16),")");
          }
          std::endl();
          goto label_34c7d4;
        }
        if (a5 != 1) { // branch-flip
          if (a5) { // branch-flip
            if (a5 != 2) goto label_34c7d0;
            a0 = &((char *)a0)[0x1bfeb];
          }
          else {
            a0 = &((char *)a0)[0xdfeb];
          }
        }
        else {
          a0 = &((char *)a0)[8];
        }
        memcpy((void *)((long)a1 + v15),a0,v16);
        ((char *)a1)[v13 + 0x101] = a7;
        v4 = (unsigned long *)((long)a1 + (unsigned long)(v13 + 0x188));
        v10 = v6[1];
        v5 = (unsigned long *)((long)a1 + (unsigned long)(v13 + 0x1dd));
        *v4 = *v6;
        v4[1] = v10;
        v10 = v6[3];
        v4[2] = v6[2];
        v4[3] = v10;
        v4[4] = v6[4];
        *(unsigned long *)((long)v4 + 0x25) = *(unsigned long *)((long)v6 + 0x25);
        v10 = v7[1];
        *v5 = *v7;
        v5[1] = v10;
        v10 = v7[3];
        v5[2] = v7[2];
        v5[3] = v10;
        v5[4] = v7[4];
        *(unsigned long *)((long)v5 + 0x25) = *(unsigned long *)((long)v7 + 0x25);
        v10 = std::operator<<(dat_4283c0,"[XMP] File:");
        v10 = std::operator<<(std::operator<<(v10,"XMP.cpp"),0x37a944);
        v10 = std::operator<<(std::ostream::operator<<(v10,0x1b3),"), Func:");
        v10 = std::operator<<(std::operator<<(v10,"MakeXmp"),"(), Error : ");
        std::ostream::_M_insert(std::operator<<(v10,"IPTC info is too big. Size = "),a4);
        std::endl();
      }
      else {
        if (a5 != 1) { // branch-flip
          if (a5) { // branch-flip
            if (a5 != 2) {
label_34c7d0:
              v18 = 4;
              goto label_34c7d4;
            }
            a0 = &((char *)a0)[0x1bfeb];
          }
          else {
            a0 = &((char *)a0)[0xdfeb];
          }
        }
        else {
          a0 = &((char *)a0)[8];
        }
        memcpy((void *)((long)a1 + v15),a0,v16);
        ((char *)a1)[v13 + 0x101] = a7;
        v4 = (unsigned long *)((long)a1 + (unsigned long)(v13 + 0x188));
        v10 = v6[1];
        v5 = (unsigned long *)((long)a1 + (unsigned long)(v13 + 0x1dd));
        *v4 = *v6;
        v4[1] = v10;
        v10 = v6[3];
        v4[2] = v6[2];
        v4[3] = v10;
        v4[4] = v6[4];
        *(unsigned long *)((long)v4 + 0x25) = *(unsigned long *)((long)v6 + 0x25);
        v10 = v7[1];
        *v5 = *v7;
        v5[1] = v10;
        v10 = v7[3];
        v5[2] = v7[2];
        v5[3] = v10;
        v5[4] = v7[4];
        *(unsigned long *)((long)v5 + 0x25) = *(unsigned long *)((long)v7 + 0x25);
      }
    }
  }
  v18 = 0;
label_34c7d4:
  if (v19 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v12[8] = 0;
  *(unsigned long *)v12 = v18;
  return *(unsigned __int128 *)v12;
}

/* ==== 0x297468 ==== */
undefined16 sub_297468(long a0,long a1,void *a2,unsigned long a3,unsigned int a4,void *a5,long *a6)
{
  long v1; // x20
  unsigned int v2; // w3
  unsigned int v3; // w21 | w3
  unsigned int *v4; // stack - 0x10 | x0
  unsigned long v5; // x0
  unsigned int *v6; // x0
  unsigned int *v7; // stack - 0x10 | x0
  char v8 [16]; // x1:x0
  unsigned int v9; // w19
  long v10; // x26
  long v11; // stack - 0x8 | x1 | x5
  
  v11 = *dat_4275e8;
  v4 = NULL;
  if ((((!a0 || !a1) || (v3 = (int)a3, !a2 || !v3)) || (!a4 || !a5)) || (!a6)) {
    v5 = 1;
    goto label_2975c4;
  }
  if (((long *)a2)[0x20]) {
    if (!((unsigned int *)a2)[0x46]) {
      v5 = 0x200;
      goto label_2975c4;
    }
    if ((a4 - 1) + v3 <= ((unsigned int *)a2)[0x46]) {
      if (((unsigned int *)a2)[0x44]) { // branch-flip
        v10 = (unsigned long)((unsigned int *)a2)[0x44] * a4;
label_297504:
        v5 = 0;
        *a6 = v10;
      }
      else {
        if (((int *)a2)[0x3e] != 0x7374737a) // branch-flip
          v5 = sub_298b38(a0,a1,a2,a3,a5);
        else {
          v5 = sub_297250();
        }
        if (!(int)v5) {
          v1 = (long)a5 + 0x140;
          v10 = 0;
          v9 = 0;
          do {
            v5 = sub_2950e8(v1,v9 + v3,&v4);
            if ((int)v5) break;
            v7 = v4;
            if (!v4) {
              v5 = 0x10000000;
              break;
            }
            while( true ) {
              if (a4 <= v9) goto label_297504;
              v2 = v9 + v3;
              if (((unsigned int *)a5)[0x5b] <= v2) break;
              v6 = &v7[1];
              v9 += 1;
              v10 += (unsigned long)*v7;
              v7 = v6;
            }
            if (((int *)a2)[0x3e] != 0x7374737a) // branch-flip
              v5 = sub_2988b8(a0,a1,a2,v2,5,v1);
            else {
              v5 = sub_2970f4(a0,a1,a2,v2,5,v1);
            }
          } while (!(int)v5);
        }
      }
      goto label_2975c4;
    }
  }
  v5 = 0x1000;
label_2975c4:
  if (v11 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v8[8] = 0;
  *(unsigned long *)v8 = v5;
  return *(unsigned __int128 *)v8;
}

/* ==== 0x2ead38 ==== */
unsigned long sub_2ead38(void *a0,char *a1,unsigned int a2,unsigned long *a3)
{
  int v1; // w0 | w20
  unsigned long v2; // x0 | x20
  long v3; // x0
  unsigned long v4; // x0
  unsigned long v5; // x2
  
  ((char *)a0)[8] = 0;
  ((unsigned long *)a0)[2] = 0;
  ((unsigned int *)a0)[6] = 0;
  ((unsigned long *)a0)[4] = 0;
  ((unsigned long *)a0)[5] = 0;
  ((unsigned int *)a0)[0x10] = 0;
  ((unsigned long *)a0)[9] = 0;
  ((unsigned long *)a0)[10] = 0;
  ((char *)a0)[0x58] = 0;
  v2 = Fsys_Open(a1,(long)a0 + 0x10);
  if ((int)v2) // branch-flip
    v5 = 0xd0;
  else {
    if (!(a2 & 1)) {
      if (a2 >> 1 & 1) {
        ((unsigned long *)a0)[5] = 0;
        ((unsigned int *)a0)[0x14] = 0;
        ((char *)a0)[0x58] = 0;
      }
label_2eae20:
      ((unsigned int *)a0)[6] = a2;
      ((unsigned int *)a0)[0x10] = 0;
      ((unsigned long *)a0)[9] = 0;
      ((char *)a0)[8] = *a1;
      *a3 = ((unsigned long *)a0)[2];
      return 0;
    }
    v3 = sub_2eac78(a0);
    ((long *)a0)[4] = v3;
    if (v3) { // branch-flip
      v4 = Fsys_Read(((unsigned long *)a0)[2],((unsigned long *)a0)[7],((unsigned int *)a0)[0xc]);
      v2 = v4 & 0xffffffff;
      v1 = v4;
      if (0 <= v1) {
        ((long *)a0)[5] = v1;
        ((int *)a0)[0x14] = v1;
        goto label_2eae20;
      }
      Fsys_Close(((unsigned long *)a0)[2]);
      ((unsigned long *)a0)[2] = 0;
      v5 = 0xe3;
    }
    else {
      Fsys_Close(((unsigned long *)a0)[2]);
      ((unsigned long *)a0)[2] = 0;
      v5 = 0xda;
      v2 = 2;
    }
  }
  return sub_2ea414(v2,"Open",v5); // tail-call
}

