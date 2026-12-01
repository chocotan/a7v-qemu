undefined16 sub_330058(void *a0)
{
  int v1; // w1
  unsigned int v2; // stack - 0x10 | w1
  bool v3; // ng | tmpng | w0
  unsigned long v4; // x0
  char v5 [16]; // x1:x0
  unsigned int v6; // stack - 0xc
  long v7; // stack - 0x8 | x1
  
  v7 = *dat_4275e8;
  if (((char *)a0)[8] != '\x01') { // branch-flip
    sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x91f,"checkIlocHeader");
    sub_32b624(0,"ERR_IC_026 iloc ver unsuport %d\n",(unsigned char)((char *)a0)[8]);
    sub_32b610(1,3,0x920,0,0);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v6 = 4;
    v1 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v1)
      _ZN3mpr3log22log_remaine_size_errorE = v1;
    v2 = 0xa8112263;
    sub_32b6b4(0 <= v1,&v2,8);
  }
  else {
    if ((((unsigned char *)a0)[0xc] & 0xf) != 4) { // branch-flip
      sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x925,"checkIlocHeader");
      sub_32b624(0,"ERR_IC_027 iloc offsetsize unsuport %d\n",((unsigned char *)a0)[0xc] & 0xf);
      sub_32b610(1,3,0x926,0,0);
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v3 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v3)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v2 = 0xa8122263;
    }
    else if ((((unsigned char *)a0)[0xc] & 0xf0) != 0x40) { // branch-flip
      sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x92b,"checkIlocHeader");
      sub_32b624(0,"ERR_IC_028 iloc length size unsuport %d\n",((unsigned char *)a0)[0xc] >> 4);
      sub_32b610(1,3,0x92c,0,0);
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v3 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v3)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v2 = 0xa8132263;
    }
    else if (((unsigned char *)a0)[0xd] & 0xf) { // branch-flip
      sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x931,"checkIlocHeader");
      sub_32b624(0,"ERR_IC_029 iloc base ofs size unsuport %d\n",((unsigned char *)a0)[0xd] & 0xf);
      sub_32b610(1,3,0x932,0,0);
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v3 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v3)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v2 = 0xa8142263;
    }
    else {
      if (!(((unsigned char *)a0)[0xd] & 0xf0)) {
        v4 = 0;
        goto label_330128;
      }
      sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x937,"checkIlocHeader");
      sub_32b624(0,"ERR_IC_030 iloc index size unsuport %d\n",((unsigned char *)a0)[0xd] >> 4);
      sub_32b610(1,3,0x938,0,0);
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v3 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v3)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v2 = 0xa8152263;
    }
    v6 = 4;
    sub_32b6b4(v3,&v2,8);
  }
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  v4 = 1;
label_330128:
  if (v7 == *dat_4275e8) {
    *(unsigned long *)&v5[8] = 0;
    *(unsigned long *)v5 = v4;
    return *(unsigned __int128 *)v5;
  }
  __stack_chk_fail(); // no-return
}
