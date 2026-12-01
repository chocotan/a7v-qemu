unsigned long sub_32c288(void *a0)
{
  char v1; // w19
  int v2; // w1
  unsigned int v3; // stack - 0x10
  unsigned long v4; // x0
  unsigned int v5; // stack - 0xc
  long v6; // stack - 0x8 | x2 | x3
  
  v1 = ((char *)a0)[8];
  v6 = *dat_4275e8;
  if (v1) { // branch-flip
    sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x1ea,"checkPitm");
    sub_32b624(0,"ERR_IC_005 Invalid pitm fullbox version %d\n",(unsigned char)v1);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v5 = 4;
    v2 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v2)
      _ZN3mpr3log22log_remaine_size_errorE = v2;
    v3 = 0x88012263;
    sub_32b6b4(0 <= v2,&v3,8);
    mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
    sub_32b610(1,3,0x1ec,0,0);
    v4 = 1;
  }
  else {
    v4 = 0;
  }
  if (v6 == *dat_4275e8)
    return v4;
  __stack_chk_fail(); // no-return
}
