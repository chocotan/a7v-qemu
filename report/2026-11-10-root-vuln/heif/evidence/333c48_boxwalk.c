undefined16 sub_333c48(void *a0,long a1,unsigned int a2)
{
  unsigned int v1; // stack - 0x34 | w28
  unsigned long v2; // stack - 0x28
  unsigned int v3; // stack - 0x34 | w0 | w1 | w28
  int v4; // stack - 0x30 | w25
  unsigned long v5; // ram 0x38251d | stack - 0x18 | x2
  bool v6; // ng | tmpng
  unsigned int v7; // w0
  unsigned long v8; // x0 | x20 | x24
  char v9 [16]; // x1:x0 | x28
  unsigned int v10; // stack - 0x28 | w1
  unsigned long v11; // x2
  unsigned int v12; // stack - 0x1c | stack - 0x20 | stack - 0x2c | w22
  unsigned int v13; // stack - 0x1c | w24
  unsigned int v14; // stack - 0x20 | w25
  int v15; // w1 | w26
  long v16; // x1 | x23 | x27
  unsigned long v17; // x0 | x28
  unsigned int v18; // stack - 0x2c | w22
  unsigned int v19; // stack - 0x1c | stack - 0x20 | stack - 0x34 | w1 | w2 | w21 | w22 | w25
  unsigned int v20; // stack - 0x1c | stack - 0x20 | stack - 0x2c | stack - 0x34 | w0 | w2 | w21 | w22 | w24 | w28
  unsigned int v21; // ram 0x382525 | stack - 0x10 | w0
  long v22; // stack - 0x8 | x1
  
  v22 = *dat_4275e8;
  v2 = 0x230002263;
  v19 = 0;
  v20 = a2;
  sub_32b6b4(0,&v2,0x10);
  v3 = 0;
  ((unsigned long *)a0)[0x34] = 0;
  ((unsigned int *)a0)[0x6a] = 0;
  ((unsigned long *)a0)[0x36] = 0;
  ((unsigned int *)a0)[0x6e] = 0;
  if (a1) { // branch-flip
    v15 = 0;
    v13 = 0;
    v14 = 0;
    v12 = 0;
    v16 = a1;
    do {
      v7 = sub_32fed0(a0,v16,&v3,a2 - v12);
      v1 = v3;
      if (!v3) {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v15 = _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (0 <= v15)
          _ZN3mpr3log22log_remaine_size_errorE = v15;
        v2 = 0x43f1e2263;
        v8 = 0 <= v15;
        v11 = 8;
        goto label_333d98;
      }
      if (0x100000000 <= (unsigned long)v12 + v3) {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v15 = _ZN3mpr3log22log_remaine_size_errorE + -0x10;
        if (0 <= v15)
          _ZN3mpr3log22log_remaine_size_errorE = v15;
        v8 = 0 <= v15;
        v2 = 0x2301e2263;
        v19 = v3;
        v20 = v12;
        goto label_333e08;
      }
      if (v7 != 0x7461646d) { // branch-flip
        if (a2 < v3) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          v15 = _ZN3mpr3log22log_remaine_size_errorE + -0x10;
          if (0 <= v15)
            _ZN3mpr3log22log_remaine_size_errorE = v15;
          v8 = 0 <= v15;
          v2 = 0x230f12263;
          v19 = v3;
          v20 = a2;
          goto label_333e08;
        }
        if (v7 != 0x64697575) { // branch-flip
          if (0x64697576 <= v7) { // branch-flip
            if (v7 == 0x70797466) {
              ((long *)a0)[0x27] = v16;
              v8 = sub_330f84(v16);
              v17 = v8 & 0xffffffff;
              if ((int)v8) {
                mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
                v6 = _ZN3mpr3log22log_remaine_size_errorE + -0x10 < 0;
                if (!v6)
                  _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
                v10 = 0x30022263;
label_333f94:
                v2 = CONCAT44(2,v10);
                v20 = v17;
                v19 = 0;
                sub_32b6b4(!v6,&v2,0x10);
                mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
                goto label_333fb0;
              }
              v14 = 1;
            }
          }
          else if (v7 == 0x6174656d) {
            ((long *)a0)[0x28] = v16;
            v8 = sub_331d90(a0,v16,v3,v12);
            v17 = v8 & 0xffffffff;
            if ((int)v8) {
              sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0xbdc,"anaBox");
              sub_32b624(0,"metabox analyze err %d\n",v17);
              mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
              v6 = _ZN3mpr3log22log_remaine_size_errorE + -0x10 < 0;
              if (!v6)
                _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
              v10 = 0x30032263;
              goto label_333f94;
            }
            v13 = 1;
          }
        }
        else {
          if (memcmp((void *)(v16 + 8),&dat_382529,0x10)) // branch-flip
            v2 = 0x230162263;
          else {
            ((long *)a0)[0x34] = v16 + 0x18;
            ((int *)a0)[0x6a] = v1 - 0x18;
            v2 = 0x230142263;
          }
          v20 = v1;
          v19 = 0;
          sub_32b6b4(0,&v2,0x10);
        }
      }
      else {
        v15 = 1;
        ((long *)a0)[0x32] = v16;
      }
      v12 += v3;
      v16 += (unsigned long)v3;
    } while ((v12 < a2) && (v3));
    sub_32b624(1,"HEIFLib CORE:%4d %s ",0xc09,"anaBox");
    sub_32b624(1,"break: box size out of header.\n");
    if ((v14) && ((v13 && (v15)))) {
      v2 = 0x230302263;
      v19 = v12;
      v20 = a2;
      sub_32b6b4(0,&v2,0x10);
      v8 = sub_333b0c(a0);
      if (v8 & 0xffff) {
        v5 = dat_38251d;
        v21 = dat_382525;
        v17 = sub_3333a4(a0,v8 & 0xffffffff,&v4);
        v8 = v17 & 0xffffffff;
        if (!(int)v17) {
          if (v18 + v4 > a2) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            if (0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10) {
              v8 = 1;
              _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
            }
            v2 = 0x264092263;
            v20 = v18;
            v11 = 0x10;
            v19 = a2;
            goto label_333d98;
          }
          for (v12 = v18; v12; v12 = v12 - 0x1000) {
            v8 = (v18 + v4) - v12;
            if (!memcmp((void *)(a1 + v8),&v5,0xc)) {
              ((unsigned long *)a0)[0x36] = v8;
              ((unsigned int *)a0)[0x6e] = v12;
              break;
            }
            if (v12 < 0x1000) break;
          }
        }
      }
      v17 = 0;
      goto label_333fb0;
    }
    sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0xc14,"anaBox");
    sub_32b624(0,"boxes are not exist : ftyp %d meta %d mdat %d\n",v14,v13,v15);
    sub_32b610(1,3,0xc15,0,0);
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v15 = _ZN3mpr3log22log_remaine_size_errorE + -0x10;
    if (0 <= v15)
      _ZN3mpr3log22log_remaine_size_errorE = v15;
    v8 = 0 <= v15;
    v2 = 0x230402263;
    v19 = v14;
    v20 = v13;
label_333e08:
    v11 = 0x10;
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
    v15 = _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (0 <= v15)
      _ZN3mpr3log22log_remaine_size_errorE = v15;
    v8 = 0 <= v15;
    v11 = 8;
    v2 = 0x478f22263;
  }
label_333d98:
  sub_32b6b4(v8,&v2,v11);
  v17 = 1;
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
label_333fb0:
  if (v22 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v9[8] = 0;
  *(unsigned long *)v9 = v17;
  return *(unsigned __int128 *)v9;
}
