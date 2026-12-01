unsigned long sub_2c1290(unsigned long a0,unsigned int a1,void *a2) // early-return
{
  unsigned int *v1; // x0
  unsigned long v2; // x0
  
  if (((!((unsigned int **)a2)[3]) || (((unsigned int *)a2)[2] <= *((unsigned int **)a2)[3])) && (v2 = sub_2c11cc(a0,((unsigned int *)a2)[2],4,(long)a2 + 0x10,(long)a2 + 0x18), (int)v2))
    return v2;
  v1 = ((unsigned int **)a2)[3];
  *(unsigned int *)(*(long *)&v1[2] + *v1 * 4UL) = a1;
  *v1 = *v1 + 1;
  return 0;
}
