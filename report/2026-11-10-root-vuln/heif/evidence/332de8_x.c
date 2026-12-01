undefined16 sub_332de8(void *a0,undefined3 a1,unsigned short *a2,unsigned short *a3,unsigned short *a4)
{
  long v1; // x23
  undefined3 v2; // w28
  unsigned short v3; // w23
  unsigned short v4; // w19
  undefined3 v5; // w3
  long *v6; // ram 0x4275e8 | x2
  unsigned long v7; // stack - 0x18 | w4 | x1
  unsigned int v8; // stack - 0x20 | w0
  int v9; // stack - 0x24 | w0
  bool v10; // ng | tmpng
  unsigned long v11; // x0
  char v12 [16]; // x1:x0 | x26
  unsigned long *v13; // x1 | x23
  long v14; // x1 | x23
  unsigned int v15; // w19
  unsigned long *v16; // x19
  unsigned long v17; // x0 | x26
  unsigned int v18; // w27
  unsigned int v19; // stack - 0x1c
  unsigned int v20; // stack - 0x10 | w1
  long v21; // stack - 0x8 | x1 | x3
  
  v6 = dat_4275e8;
  v21 = *dat_4275e8;
  v13 = &v7;
  *a2 = 0;
  v16 = ((unsigned long **)a0)[0x2c];
  *a3 = 0;
  *a4 = 0;
  if (v16) { // branch-flip
    v7 = *v16;
    v20 = *(unsigned int *)&v16[1];
    v11 = sub_32c6c8(a0,v13,v6,0);
    v17 = v11 & 0xffffffff;
    if (!(int)v11) {
      v14 = (long)v16 + 0xc;
      v18 = ((unsigned int)v7 & 0xff00ff00) >> 8 | ((unsigned int)v7 & 0xff00ff) << 8;
      for (v18 = v18 >> 0x10 | v18 << 0x10; v18; v18 = v18 - v15) {
        v3 = *(unsigned short *)(v14 + 10);
        v4 = (unsigned short)CONCAT21(v3,*(char *)(v14 + 0xb));
        if (*(int *)(v14 + 4) != 0x626d6874) { // branch-flip
          v14 += v4 * 2UL + 0xc;
          v15 = (unsigned int)v4 * 2 + 0xc;
        }
        else {
          if (v4 != 1) {
            sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x2ee,"getScnThumbItemIdForAna");
            sub_32b624(0,"Invaid iref refcount %d\n",v3);
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v19 = 4;
            if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
              v17 = 1;
              _ZN3mpr3log22log_remaine_size_errorE -= 8;
            }
            v8 = 0xa8052263;
            sub_32b6b4(v17,&v8,8);
            mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
            sub_32b610(1,3,0x2f0,0,0);
            goto label_333050;
          }
          v1 = v14 + 0xe;
          if ((a1 & 0xffff) == (CONCAT21(*(unsigned short *)(v14 + 0xc),*(char *)(v14 + 0xd)) & 0xffff)) {
            v5 = CONCAT21(*(unsigned short *)(v14 + 8),*(char *)(v14 + 9));
            v2 = v5 & 0xffff;
            v3 = (unsigned short)v5;
            if (sub_32c504(a0,v2) & 0xff) // branch-flip
              *a4 = v3;
            else {
              if (!(sub_332c90(a0,v2,&v9) & 0xff)) {
                sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x307,"getScnThumbItemIdForAna");
                sub_32b624(0,"isThumbOrScnItem\n");
                mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
                if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
                  v17 = 1;
                  _ZN3mpr3log22log_remaine_size_errorE -= 8;
                }
                v8 = 0xa8072263;
label_333160:
                v19 = 4;
                sub_32b6b4(v17,&v8,8);
                goto label_332ed0;
              }
              if (v9 != 2) { // branch-flip
                if (v9 != 1) {
                  sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x302,"getScnThumbItemIdForAna");
                  sub_32b624(0,"Invaid imgType %d\n",v9);
                  mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
                  if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -8) {
                    v17 = 1;
                    _ZN3mpr3log22log_remaine_size_errorE -= 8;
                  }
                  v8 = 0xa8062263;
                  goto label_333160;
                }
                *a2 = v3;
              }
              else {
                *a3 = v3;
              }
            }
          }
          v15 = 0xe;
          v14 = v1;
        }
        if (v18 < v15) break;
      }
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0x319,"getScnThumbItemIdForAna");
      sub_32b624(1,"Pitm %d Scn %d Thmb %d\n",a1 & 0xffff,*a2,*a3);
      goto label_333054;
    }
    sub_32b610(1,3,0x2d9,0,0);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v19 = 4;
    v10 = _ZN3mpr3log22log_remaine_size_errorE + -8 < 0;
    if (!v10)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v8 = 0xa8212263;
    v13 = (unsigned long *)&v8;
  }
  else {
    sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x2ce,"getScnThumbItemIdForAna");
    sub_32b624(0,"m_irefAddr is NULL\n");
    sub_32b610(1,3,0x2cf,0,0);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v10 = _ZN3mpr3log22log_remaine_size_errorE + -8 < 0;
    if (!v10)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v7 = 0x4a8042263;
  }
  sub_32b6b4(!v10,v13,8);
label_332ed0:
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
label_333050:
  v17 = 1;
label_333054:
  if (v21 == *dat_4275e8) {
    *(unsigned long *)&v12[8] = 0;
    *(unsigned long *)v12 = v17;
    return *(unsigned __int128 *)v12;
  }
  __stack_chk_fail(); // no-return
}
