undefined16 sub_331ac0(unsigned long a0,void *a1,unsigned long a2)
{
  unsigned int v1; // w21
  unsigned long v2; // stack - 0x10
  bool v3; // ng | tmpng | w0
  int v4; // w0
  unsigned long v5; // x0
  char v6 [16]; // x1:x0
  unsigned int v7; // stack - 0x10 | w1
  unsigned int *v8; // x19
  unsigned int v9; // w20
  long v10; // stack - 0x8 | x1 | x3
  
  v10 = *dat_4275e8;
  if (a1) { // branch-flip
    if (7 < (unsigned int)a2) {
      v8 = &((unsigned int *)a1)[2];
      v9 = (unsigned int)a2 - 8;
      do {
        if (v9 <= 7) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          v3 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
          if (v3)
            _ZN3mpr3log22log_remaine_size_errorE -= 8;
          v7 = 0x78322263;
          goto label_331b30;
        }
        v1 = (*v8 & 0xff00ff00) >> 8 | (*v8 & 0xff00ff) << 8;
        v1 = v1 >> 0x10 | v1 << 0x10;
        if (!v1 || v9 < v1) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          v3 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
          if (v3)
            _ZN3mpr3log22log_remaine_size_errorE -= 8;
          v7 = 0x78332263;
          goto label_331b30;
        }
        v4 = (unsigned long)*(unsigned long *)v8 >> 0x20;
        if (v4 != 0x6f637069) { // branch-flip
          if (v4 != 0x616d7069) { // branch-flip
            v2 = 0x478362263;
            sub_32b6b4(0,&v2,8);
          }
          else if (sub_331780(a0,v8)) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v3 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
            if (v3)
              _ZN3mpr3log22log_remaine_size_errorE -= 8;
            v7 = 0x78352263;
            goto label_331b30;
          }
        }
        else if (!(sub_330da4(a0,v8) & 0xff)) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          v3 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
          if (v3)
            _ZN3mpr3log22log_remaine_size_errorE -= 8;
          v7 = 0x78342263;
          goto label_331b30;
        }
        v8 = (unsigned int *)((long)v8 + (unsigned long)v1);
        v9 -= v1;
      } while (v9);
      v5 = 1;
      goto label_331b4c;
    }
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,a1,a2,0);
    v3 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (v3)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v7 = 0x78302263;
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,0,a2,0);
    v3 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (v3)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v7 = 0x78312263;
  }
label_331b30:
  v2 = CONCAT44(4,v7);
  sub_32b6b4(v3,&v2,8);
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
  v5 = 0;
label_331b4c:
  if (v10 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v6[8] = 0;
  *(unsigned long *)v6 = v5;
  return *(unsigned __int128 *)v6;
}
