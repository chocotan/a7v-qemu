undefined16 sub_335d98(void *a0,int a1,unsigned short *a2)
{
  unsigned short v1; // stack - 0xa | w21
  unsigned short v2; // stack - 0xc | w21
  unsigned short v3; // stack - 0xe | w21
  unsigned long v4; // x0
  unsigned long v5; // x0
  char v6 [16]; // x1:x0 | x20
  unsigned long v7; // x0 | x20
  unsigned short v8; // stack - 0xa | stack - 0xc | stack - 0xe | w21
  long v9; // stack - 0x8 | x1
  
  v9 = *dat_4275e8;
  v4 = sub_32c388(((unsigned long *)a0)[2],0);
  if (v4 & 0xffff) { // branch-flip
    v3 = 0;
    v2 = 0;
    v1 = 0;
    v5 = sub_332de8(((unsigned long *)a0)[2],v4 & 0xffffffff,&v3,&v2,&v1);
    v7 = v5 & 0xffffffff;
    if (!(int)v5) {
      if (a1) { // branch-flip
        if (a1 != 1) { // branch-flip
          if (a1 != 2) { // branch-flip
            if (a1 != 3) // branch-flip
              v8 = 0;
            else {
              sub_32b624(1,"HEIFLib CORE:%4d %s ",0x1d0,"getItemIdFromIndex");
              sub_32b624(1,"thumbJpg %d\n",v1);
              v8 = v1;
            }
          }
          else {
            sub_32b624(1,"HEIFLib CORE:%4d %s ",0x1cd,"getItemIdFromIndex");
            sub_32b624(1,"thumb %d\n",v2);
            v8 = v2;
          }
        }
        else {
          sub_32b624(1,"HEIFLib CORE:%4d %s ",0x1ca,"getItemIdFromIndex");
          sub_32b624(1,"s %d\n",v2);
          v8 = v3;
        }
      }
      else {
        sub_32b624(1,"HEIFLib CORE:%4d %s ",0x1c8,"getItemIdFromIndex");
        sub_32b624(1,"p %d\n",v2);
        v8 = (short)v4;
      }
      *a2 = v8;
    }
  }
  else {
    v7 = 1;
    sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x1bb,"getItemIdFromIndex");
    sub_32b624(0,"Cant find pitm\n");
    sub_32b610(1,3,0x1bc,0,0);
  }
  if (v9 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v6[8] = 0;
  *(unsigned long *)v6 = v7;
  return *(unsigned __int128 *)v6;
}
