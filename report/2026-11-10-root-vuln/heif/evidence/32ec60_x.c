undefined16 sub_32ec60(long *a0,unsigned int a1,unsigned long *a2,unsigned long *a3,int *a4,unsigned int *a5)
{
  unsigned int v1; // stack - 0x10
  int v2; // w0 | w1
  unsigned long v3; // x0
  long v4; // x0 | x22
  char v5 [16]; // x1:x0 | x20
  unsigned long *v6; // x19
  unsigned long v7; // x0 | x20
  unsigned int v8; // stack - 0xc
  long v9; // stack - 0x8 | x0 | x2
  
  v9 = *dat_4275e8;
  v6 = *(unsigned long **)(*a0 + 0x1e8);
  sub_32bd04(a0,*a0,0);
  v3 = sub_32bde4(a0,a1);
  *a2 = 0;
  *a3 = 0;
  v7 = v3 & 0xffffffff;
  *a4 = 0;
  *a5 = (int)v3;
  switch(v7) {
    case 0:
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0x73f,"getWriteListAddrAndSize");
      sub_32b624(1,"***MAIN\n");
      *a2 = v6[3];
      *a3 = v6[4];
      for (v4 = 0; (unsigned int)v4 < (unsigned int)sub_32ec50(a0); v4 = v4 + 1) {
        *a4 = *a4 + *(int *)&v6[v4 * 3 + 5];
      }
      goto label_32ed3c;
    case 1:
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0x747,"getWriteListAddrAndSize");
      sub_32b624(1,"***SCN\n");
      *a2 = v6[0x1e];
      *a3 = v6[0x1f];
      v2 = *(int *)&v6[0x20];
      break;
    case 2:
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0x74d,"getWriteListAddrAndSize");
      sub_32b624(1,"***TMB\n");
      *a2 = *v6;
      *a3 = v6[1];
      v2 = *(int *)&v6[2];
      break;
    case 3:
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0x753,"getWriteListAddrAndSize");
      sub_32b624(1,"***TMBJPEG\n");
      *a2 = v6[0x24];
      *a3 = v6[0x25];
      v2 = *(int *)&v6[0x26];
      break;
    case 4:
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0x739,"getWriteListAddrAndSize");
      sub_32b624(1,"***EXIF\n");
      *a2 = v6[0x21];
      *a3 = v6[0x22];
      v2 = *(int *)&v6[0x23];
      break;
    case 5:
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0x733,"getWriteListAddrAndSize");
      sub_32b624(1,"***XMP\n");
      v4 = *a0;
      *a2 = *(unsigned long *)(v4 + 0x1b0);
      v2 = *(int *)(v4 + 0x1c0);
      *a3 = *(unsigned long *)(v4 + 0x1b8);
      break;
    default:
      sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x759,"getWriteListAddrAndSize");
      sub_32b624(0,"ERR_IC_023 Invalid write list id %d\n",v7);
      sub_32b610(0,3,0x75a,0,0);
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v8 = 4;
      v2 = _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (0 <= v2)
        _ZN3mpr3log22log_remaine_size_errorE = v2;
      v1 = 0xa80e2263;
      sub_32b6b4(0 <= v2,&v1,8);
      v7 = 1;
      mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
      goto label_32ed3c;
    
  }
  v7 = 0;
  *a4 = v2;
label_32ed3c:
  if (v9 == *dat_4275e8) {
    *(unsigned long *)&v5[8] = 0;
    *(unsigned long *)v5 = v7;
    return *(unsigned __int128 *)v5;
  }
  __stack_chk_fail(); // no-return
}
