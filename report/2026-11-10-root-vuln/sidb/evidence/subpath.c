### 0x1ee16c
undefined16 sub_1ee16c(unsigned long a0,unsigned long a1,unsigned long a2,char *a3)
{
  char v1 [4096]; // stack - 0x1008
  unsigned long v2; // x0
  char v3 [16]; // x1:x0 | x20
  long v4; // stack - 0x8 | x0 | x4
  
  v4 = *dat_4275e8;
  v2 = sidb::RestorateFilePath();
  if (!(int)v2)
    strncpy(a3,v1,0x106);
  if (v4 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v3[8] = 0;
  *(unsigned long *)v3 = v2 & 0xffffffff;
  return *(unsigned __int128 *)v3;
}

### 0x1edd28
undefined16 sub_1edd28(unsigned long a0,unsigned long a1,unsigned long a2,unsigned int a3,int a4,void *a5,char *a6)
{
  char v1 [4096]; // stack - 0x1008
  unsigned int v2 [4]; // stack - 0x1038 | w0
  char v3 [32]; // stack - 0x1028
  unsigned long v4; // x0
  unsigned long v5; // x0 | x25
  char *v6; // x0 | x19
  char *v7; // x0
  char v8 [16]; // x1:x0 | x23
  unsigned int v9; // w21
  unsigned int v10; // w20 | w26
  long v11; // stack - 0x8 | x0 | x4
  
  v11 = *dat_4275e8;
  v4 = sidb::RestorateFilePath();
  if (!(int)v4) {
    v5 = strnlen(v1,0x1000);
    __snprintf_chk((char *)v2,0x10,1,0x10,"%04d",(unsigned long)(a3 & 0xffff));
    *(unsigned int *)&v1[a4 + (int)v5] = v2[0];
    v6 = strstr(v1,"\\YYYYMMDD\\");
    if (v6) { // branch-flip
      v5 = 8;
      v9 = 10;
      __snprintf_chk(v3,0x20,1,0x20,"%04u%02u%02u",(long)((short *)a5)[1],(long)((char *)a5)[4],(long)((char *)a5)[5]);
    }
    else {
      v6 = strstr(v1,"\\YYYYMM\\");
      if (v6) { // branch-flip
        v9 = 8;
        v5 = 6;
        __snprintf_chk(v3,0x20,1,0x20,"%04u%02u",(long)((short *)a5)[1],(long)((char *)a5)[4]);
      }
      else {
        v6 = strstr(v1,"\\YYYY\\");
        if (!v6) {
          strncpy(a6,v1,0x106);
          goto label_1edee0;
        }
        v9 = 6;
        v5 = 4;
        __snprintf_chk(v3,0x20,1,0x20,"%04u",(long)((short *)a5)[1]);
      }
    }
    v10 = (int)v1;
    v7 = stpncpy(a6,v1,(unsigned int)((int)v6 - v10));
    v10 = (int)v6 - v10;
    stpncpy(stpncpy(v7,v3,v5),&v1[(unsigned int)(v9 + v10)],(unsigned int)((0x106U - (int)v5) - v10));
  }
label_1edee0:
  if (v11 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v8[8] = 0;
  *(unsigned long *)v8 = v4 & 0xffffffff;
  return *(unsigned __int128 *)v8;
}

### 0x1edf20
undefined16 sub_1edf20(unsigned long a0,unsigned long a1,unsigned long a2,unsigned int a3,unsigned int a4,char a5,unsigned short *a6,int a7)
{
  unsigned int v1; // w21
  int v2; // w22
  void *v3; // stack + 0x0 | x28
  char *v4; // stack + 0x8 | x26
  char v5 [4096]; // stack - 0x2008
  char v6 [4096]; // stack - 0x1008
  char v7 [32]; // stack - 0x2028
  unsigned short v8; // stack - 0x2038 | w1
  long v9; // stack - 0x2040
  unsigned long v10; // x0
  char *v11; // stack - 0x2050 | x0 | x8
  char v12 [16]; // x1:x0 | x24
  unsigned int v13; // w4
  void *v14; // stack + 0x0 | x28
  char *v15; // stack + 0x8 | x26
  unsigned short v16; // stack - 0x203f | w1
  char v17; // stack - 0x203d | w1
  char v18; // stack - 0x2036 | w1
  long v19; // stack - 0x8 | x0 | x4
  
  v4 = v15;
  v3 = v14;
  a3 &= 0xffff;
  v19 = *dat_4275e8;
  v10 = sidb::RestorateFilePath();
  if (!(int)v10) {
    v11 = strstr(v5,"\\YYMMDD\\");
    if (v11) { // branch-flip
      __snprintf_chk(v7,0x20,1,0x20,"%02u%02u%02u",(unsigned long)(unsigned int)(int)(((short *)v3)[1] % 100),(long)((char *)v3)[4],(long)((char *)v3)[5]);
      v2 = (int)v5;
      v13 = (int)v11 - v2;
      v11 = (char *)__stpncpy_chk(v6,v5,(int)v11 - v2,0x1000);
      stpncpy(stpncpy(v11,v7,6),&v5[v13 + 8],(unsigned int)(0x100 - v13));
    }
    else {
      strncpy(v6,v5,0x106);
    }
    v1 = a7 + (int)strnlen(v6,0x1000);
    __snprintf_chk((char *)&v8,0x10,1,0x10,"%03d",(unsigned long)(a4 & 0xffff));
    *(unsigned short *)&v6[v1] = v8;
    v6[v1 + 2UL] = v18;
    v6[v1 + 3] = a5;
    if ((a3 - 0x2711 & 0xffff) <= 0x658e)
      __snprintf_chk(&v9,5,1,5,"%c%03d",(unsigned long)((a3 - 10000) / 1000 + 0x41 & 0xff),(unsigned long)(a3 % 1000));
    *(unsigned short *)&v6[v1 + 4] = v16;
    v6[(v1 + 4) + 2UL] = v17;
    *(unsigned short *)&v6[v1 + 0xe] = *a6;
    strncpy(v4,v6,0x106);
  }
  if (v19 == *dat_4275e8) {
    *(unsigned long *)&v12[8] = 0;
    *(unsigned long *)v12 = v10 & 0xffffffff;
    return *(unsigned __int128 *)v12;
  }
  __stack_chk_fail(); // no-return
}

