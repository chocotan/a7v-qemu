unsigned long sub_2c1504(long a0,int a1,int a2,struct_0 *a3) // early-return x2, return-dupe
{
  long v1; // x1
  unsigned int *v2; // x0
  unsigned long v3; // x0
  int *v4; // x2
  
  if (!a0 || !a1)
    return 1;
  if (!a3)
    return 1;
  v4 = a3->field_0x18;
  if ((v4) && (v4[1] == a2)) {
    *v4 = *v4 + a1;
    return 0;
  }
  if (((!a3->field_0x10) || (a3->field_0x0 <= *a3->field_0x10)) && (v3 = sub_2c11cc(a0,a3->field_0x0,8,&a3->field_0x4[4],&a3->field_0x10), (int)v3))
    return v3;
  v2 = a3->field_0x10;
  v1 = (*v2 & 0x7fffffffUL) * 8;
  v4 = (int *)(*(long *)&v2[2] + v1);
  *(int *)(*(long *)&v2[2] + v1) = a1;
  v4[1] = a2;
  *v2 = *v2 + 1;
  a3->field_0x18 = v4;
  return 0;
}
