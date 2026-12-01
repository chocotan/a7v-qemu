undefined16 sub_335f88(void *a0,unsigned short a1,unsigned int *a2)
{
  char v1 [16]; // stack - 0x18
  unsigned char v2; // stack - 0x39 | w0
  int v3; // stack - 0x38 | w1
  unsigned long v4; // stack - 0x20
  unsigned int v5; // stack - 0x34 | w1
  unsigned int v6; // stack - 0x30 | w0
  unsigned int v7; // stack - 0x2c | w0
  unsigned int v8; // stack - 0x24 | w0
  unsigned int v9; // stack - 0x28 | w0
  int v10; // w0
  unsigned long v11; // x0
  char v12 [16]; // x1:x0 | x20
  unsigned long v13; // x0 | x20
  long v14; // x24
  long v15; // stack - 0x8 | x0 | x1
  
  v15 = *dat_4275e8;
  v2 = 10;
  memset(a2,0,0x80);
  v11 = ((unsigned long *)a0)[2];
  if (sub_332558(v11,a1,v1,&v2) != 1) { // branch-flip
    for (v14 = 0; (int)v14 < (int)v2; v14 = v14 + 1) {
      v3 = 0;
      v4 = 0;
      sub_332678(((long *)a0)[2],*(long *)(((long *)a0)[2] + 0x168) + 8,(unsigned char)v1[v14],&v3,&v4);
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0x1f7,"GetImageProperty");
      sub_32b624(1,"* %c%c%c%c\n",(unsigned char)((char *)&v3)[3],(unsigned char)((char *)&v3)[2],(unsigned char)((char *)&v3)[1],(unsigned char)(char)v3);
      sub_32b624(1,"HEIFLib CORE:%4d %s ",0x1f8,"GetImageProperty");
      sub_32b624(1,"typeAddr 0x%x\n",v4);
      if (v3 == 0x726c6f63) {
        v10 = sub_332a70(((unsigned long *)a0)[2],v4,&v5);
        *a2 = v5;
        if (!v10) {
          sub_32b624(1,"HEIFLib CORE:%4d %s ",0x1fe,"GetImageProperty");
          sub_32b624(1,"color %d\n",v5);
        }
      }
      if (v3 == 0x43637668) {
        v10 = sub_3328f8(((unsigned long *)a0)[2],v4,&v6);
        if (!v10) {
          sub_32b624(1,"HEIFLib CORE:%4d %s ",0x205,"GetImageProperty");
          sub_32b624(1,"chroma %d\n",v6);
          a2[1] = v6;
        }
        v10 = sub_3327ec(((unsigned long *)a0)[2],v3,v4,&a2[4],&a2[0xc]);
        if (!v10) {
          sub_32b624(1,"HEIFLib CORE:%4d %s ",0x20c,"GetImageProperty");
          sub_32b624(1,"hvcc OK\n");
        }
      }
      if (v3 == 0x746f7269) {
        v10 = sub_3326b0(((unsigned long *)a0)[2],v4,&v7);
        if (v10) { // branch-flip
          sub_32b624(0,"HEIFLib CORE:ERROR %4d %s ",0x217,"GetImageProperty");
          sub_32b624(0,"angle err\n");
        }
        else {
          sub_32b624(1,"HEIFLib CORE:%4d %s ",0x214,"GetImageProperty");
          sub_32b624(1,"angle %d\n",v7);
          a2[0x1e] = v7;
        }
      }
      if ((v3 == 0x65707369) && (v10 = sub_332bfc(((unsigned long *)a0)[2],0x65707369,v4,&v9,&v8), !v10)) {
        sub_32b624(1,"HEIFLib CORE:%4d %s ",0x220,"GetImageProperty");
        sub_32b624(1,"width %d\n",v9);
        sub_32b624(1,"HEIFLib CORE:%4d %s ",0x221,"GetImageProperty");
        sub_32b624(1,"height %d\n",v8);
        a2[2] = v9;
        a2[3] = v8;
      }
    }
    v13 = 0;
  }
  else {
    v13 = 1;
    sub_32b624();
    sub_32b624();
  }
  if (v15 != *dat_4275e8)
    __stack_chk_fail(); // no-return
  *(unsigned long *)&v12[8] = 0;
  *(unsigned long *)v12 = v13;
  return *(unsigned __int128 *)v12;
}
