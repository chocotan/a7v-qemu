int sub_331d90(void *a0,long a1,unsigned int a2,int a3)
{
  int v1; // w1
  unsigned long v2; // stack - 0x18 | x2
  unsigned int v3 [3]; // stack - 0x10 | stack - 0x24 | w0 | w1 | w21
  bool v4; // ng | tmpng | w0 | w19 | w21
  unsigned int v5; // w0
  int v6; // w0 | w1 | w19 | w21
  unsigned int v7; // stack - 0x18 | w0 | w1
  unsigned long v8; // x2
  unsigned int v9; // stack - 0xc | w19
  unsigned long *v10; // x27
  unsigned long v11; // stack - 0x10 | x3
  long v12; // stack - 0x8 | x1 | x2
  
  v12 = *dat_4275e8;
  v3[0] = 0;
  if (a1) { // branch-flip
    a3 += 0xc;
    v2 = 0x33af02263;
    v11 = CONCAT44(((unsigned int *)&v11)[1],a2);
    sub_32b6b4(0,&v2,0xc);
    ((unsigned int *)a0)[0x66] = a2;
    v10 = (unsigned long *)(a1 + 0xc);
    if (a2 <= 0xb) {
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v4)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v7 = 0x77002263;
      goto label_331e14;
    }
    v9 = a2 - 0xc;
    do {
      v5 = sub_32fed0(a0,v10,v3,v9);
      if (!v3[0]) {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (v4)
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        v2 = 0x477102263;
        goto label_331e20;
      }
      if (v3[0] == 1) {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (v4)
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        v7 = 0x77112263;
        goto label_331e14;
      }
      if ((unsigned long)a2 < (unsigned long)((long)v10 - a1)) {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (v4)
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        v7 = 0x3a002263;
        goto label_331e14;
      }
      if (v9 < v3[0]) {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -0x10;
        if (v4)
          _ZN3mpr3log22log_remaine_size_errorE -= 0x10;
        v8 = 0x10;
        v2 = 0x277f62263;
        v11 = CONCAT44(v9,v3[0]);
        goto label_332024;
      }
      if (v5 != 0x6d746970) { // branch-flip
        if (0x6d746971 <= v5) { // branch-flip
          if (v5 != 0x726c6468) { // branch-flip
            if (v5 != 0x74616469) { // branch-flip
              if (v5 == 0x70727069) {
                ((int *)a0)[0x5c] = a3;
                if (!(sub_331ac0(a0,v10,v3[0]) & 0xff)) {
                  mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
                  v6 = _ZN3mpr3log22log_remaine_size_errorE + -8;
                  if (0 <= v6)
                    _ZN3mpr3log22log_remaine_size_errorE = v6;
                  v2 = 0x43af32263;
                  sub_32b6b4(0 <= v6,&v2,8);
                  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
                  ((unsigned long *)a0)[0x2d] = 0;
                  ((unsigned int *)a0)[0x5c] = 0;
                  goto label_332338;
                }
                ((unsigned long **)a0)[0x2d] = v10;
              }
            }
            else {
              ((unsigned long **)a0)[0x2f] = v10;
            }
          }
          else {
            v6 = sub_3303dc(v10);
            if (v6) {
              mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
              v4 = _ZN3mpr3log22log_remaine_size_errorE + -8 < 0;
              if (!v4)
                _ZN3mpr3log22log_remaine_size_errorE -= 8;
              v7 = 0x77122263;
              goto label_332220;
            }
            ((unsigned long **)a0)[0x29] = v10;
          }
        }
        else if (v5 != 0x66657269) { // branch-flip
          if (v5 != 0x666e6969) { // branch-flip
            if (v5 == 0x636f6c69) {
              v2 = *v10;
              v11 = v10[1];
              v6 = sub_330058(&v2);
              if (v6) {
                mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
                v3[2] = 4;
                v1 = _ZN3mpr3log22log_remaine_size_errorE + -8;
                if (0 <= v1)
                  _ZN3mpr3log22log_remaine_size_errorE = v1;
                v3[1] = 0x77142263;
                sub_32b6b4(0 <= v1,&v3[1],8);
                mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
                ((unsigned long *)a0)[0x30] = 0;
                goto label_33223c;
              }
              ((unsigned long **)a0)[0x30] = v10;
              ((int *)a0)[0x62] = a3;
            }
          }
          else {
            if (!(sub_330b40(a0,v10,v3[0]) & 0xff)) {
              mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
              v6 = _ZN3mpr3log22log_remaine_size_errorE + -8;
              if (0 <= v6)
                _ZN3mpr3log22log_remaine_size_errorE = v6;
              v2 = 0x43af22263;
              sub_32b6b4(0 <= v6,&v2,8);
              mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
              ((unsigned long *)a0)[0x2b] = 0;
              goto label_332338;
            }
            ((unsigned long **)a0)[0x2b] = v10;
          }
        }
        else {
          if (!(sub_330890(a0,v10,v3[0]) & 0xff)) {
            mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
            v6 = _ZN3mpr3log22log_remaine_size_errorE + -8;
            if (0 <= v6)
              _ZN3mpr3log22log_remaine_size_errorE = v6;
            v2 = 0x43af12263;
            sub_32b6b4(0 <= v6,&v2,8);
            mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
            ((unsigned long *)a0)[0x2c] = 0;
label_332338:
            v6 = 1;
            goto label_33223c;
          }
          ((unsigned long **)a0)[0x2c] = v10;
        }
      }
      else {
        v6 = sub_32c288(v10);
        if (v6) {
          mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
          v4 = _ZN3mpr3log22log_remaine_size_errorE + -8 < 0;
          if (!v4)
            _ZN3mpr3log22log_remaine_size_errorE -= 8;
          v7 = 0x77132263;
label_332220:
          v2 = CONCAT44(4,v7);
          sub_32b6b4(!v4,&v2,8);
          mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
          goto label_33223c;
        }
        ((unsigned long **)a0)[0x2a] = v10;
      }
      a3 += v3[0];
      v9 -= v3[0];
      v10 = (unsigned long *)((long)v10 + (unsigned long)v3[0]);
    } while (v9);
    sub_32b624(1,"HEIFLib CORE:%4d %s ",0xb36,"anaBoxMeta");
    sub_32b624(1,"complete parse metabox\n");
    if ((((((long *)a0)[0x30]) && (((long *)a0)[0x2d])) && (((long *)a0)[0x2b])) && (((((long *)a0)[0x2a] && (((long *)a0)[0x29])) && (((long *)a0)[0x2c])))) {
      if (!(sub_330640(a0) & 0xff)) {
label_332514:
        v2 = 0x4771f2263;
        sub_32b6b4(0,&v2,8);
        v6 = 0;
        goto label_33223c;
      }
      if (sub_331234(a0,&v3[1]) & 0xffff) { // branch-flip
        if (((long *)a0)[0x2f]) goto label_332514;
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (v4)
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        v7 = 0x77182263;
      }
      else {
        mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
        v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
        if (v4)
          _ZN3mpr3log22log_remaine_size_errorE -= 8;
        v7 = 0x3fff2263;
      }
    }
    else {
      mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE);
      v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
      if (v4)
        _ZN3mpr3log22log_remaine_size_errorE -= 8;
      v7 = 0x3ffe2263;
    }
    v8 = 8;
    v2 = CONCAT44(4,v7);
label_332024:
    sub_32b6b4(v4,&v2,v8);
  }
  else {
    mpr::thread::normalLock::lock(_ZN3mpr3log6s_lockE,dat_4275e8,0);
    v4 = 0 <= _ZN3mpr3log22log_remaine_size_errorE + -8;
    if (v4)
      _ZN3mpr3log22log_remaine_size_errorE -= 8;
    v7 = 0x78f32263;
label_331e14:
    v2 = CONCAT44(4,v7);
label_331e20:
    sub_32b6b4(v4,&v2,8);
  }
  v6 = 1;
  mpr::thread::normalLock::unlock(_ZN3mpr3log6s_lockE);
label_33223c:
  if (v12 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  return v6;
}
