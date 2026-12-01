# evidence index (mp4-xml)

- decomp_key.c — kuna C decompilation of the cited functions.
- _Load_df8a8.c — full mpr::_Load (0xdf8a8); shows /M4ROOT/MEDIAPRO.XML discovery at load.
- stsz_297468.dis — AArch64 disassembly of stsz sample-size reader 0x297468; bound check `(a4-1)+v3 <= [a2+0x118]` visible around 0x297480.
- xml_243a2c.dis — XML_Parse-driven media-profile reader.
- scan_4cc.py / adrp_xref.py — read-only scripts used to find MP4 4CC comparisons and string cross-references.
