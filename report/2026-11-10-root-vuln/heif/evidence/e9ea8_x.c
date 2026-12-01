long sub_e9ea8(char *a0) // early-return x4
{
  unsigned int v1; // w0
  
  v1 = (unsigned int)strnlen(a0,0x105);
  if (v1 < 4)
    return 0;
  a0 = &a0[v1 - 4];
  if (!strncasecmp(a0,".JPG",4))
    return 1;
  if (!strncasecmp(a0,".ARW",4))
    return 2;
  if (strncasecmp(a0,".HIF",4))
    return (unsigned long)(strncasecmp(a0,".WAV",4) == 0) << 3;
  return 4;
}
