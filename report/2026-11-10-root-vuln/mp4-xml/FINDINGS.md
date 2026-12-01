# A7M5 libmpr — MP4 / XML (NRT, XMP, MEDIAPRO) read-only audit

Target: `runtime/original-usr/lib/libmpr.so`
SHA256 `23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a` (verified)
Status: **partial / in progress**. Static only; no VM, no device, no writes to the original.
All VAs are file/link-time VAs of the unrebased DYN.

## 0. Bottom line (as of this pass)

- **No file-content → controlled write → control-flow chain has been demonstrated yet.**
  No root RCE claim can be made. No OOB read/DoS claim is made either; the audit is incomplete.
- The most exposed newly confirmed path is **not** a video clip: `<drive>:/M4ROOT/MEDIAPRO.XML`
  is discovered and parsed **during media load**, before any playback/user action
  (`mpr::_Load` 0xdf8a8 → `sub_224008`/`sub_224198` → vtable methods 0x227a68/0x22b5d0 →
  `sub_233004` → `sub_2424e8` → `sub_243a2c` → `XML_Parse` 0x95030).
  Confidence **high** for reachability, **unproven** for memory corruption.
- NRT metadata is an **MP4 metadata box**, not a sidecar XML: `jumd`/`@NRT` + `sony.nrt_meta.v1`
  strings at 0x37a219; `mpr::ParseNrtFileFromMp4` 0xd1038 reads the first 2 MiB of the file and
  feeds it to the NRT parser `sub_31c3a8` → `sub_3022a0`. That function has **no xref inside
  libmpr** (exported/only reachable from another module), so its live reachability is unproven.
- The MP4 demuxer is a full in-tree parser (libXavcMp4 / libmp4sdk code in 0x27xxxx–0x2exxxx).
  It was located and the sample-size path was inspected; the rest is **not yet audited**.
- `GetMovieSignatureNrtInfo` 0xeb9b8 and `GetLutNrtInfo` 0xeb898 consume an already-parsed
  `NrtMetaWrapper`; they do not read files. `_conv_gps_from_nrt_to_defstruct` 0xeb690 likewise.

## 1. XML_Parse call sites — what each one is

| # | Caller / VA | XML_Parse | Role | Input source | Evidence |
|---|---|---|---|---|---|
| 1 | `sub_243a2c` | 0x95030 | XAVC **MediaProfile XML** reader, chunked | file handle set by `sub_2424e8`; file opened by `sub_223a64`/`sub_223ad4` | `evidence/xml_243a2c.dis`, `decomp_key.c` |
| 2 | `sub_306b34` | (same import) | generic element + character-data XML reader | memory buffer given by `sub_301720`; caller unresolved (no direct xref) | `decomp_key.c` |
| 3 | XMP `AnalyzeXmpTag` 0x34bf4c | 0x34bfb8 | still-image XMP APP1 parser (JPEG/HEIF) | JPEG/HEIF XMP segment | prior worker evidence, out of this task's video scope |
| 4 | `sub_34c48c` | 0x34c578 | XMP **extraction helper**, searches `</rdf:Description>` | caller buffer (still-image MakeXmp 0x34c64c) | `decomp_key.c` |

### 1.1 MEDIAPRO.XML path (call site #1) — reachable at load

`mpr::_Load` 0xdf8a8 (decompiled in `evidence/_Load_df8a8.c`):
- builds `"<drive>:/M4ROOT/MEDIAPRO.XML"` (string 0x36ee7f; ADRP xrefs 0xdfcf4, 0xe03a0),
- `Fsys_FindFirst(path, 0xffffff80, statbuf)` at 0xdfcf4..0xdfd20,
- on success: `sub_224008(index, path)` (0xdfd38) then `sub_224198(index, flags, ro)` (0xdfd48).

`sub_224008` 0x224008 allocates a 0xe4c38-byte parser object (`operator new(0xe4c38)`), constructs
it with `sub_2343d4` (vptr 0x423440), and calls `vtable[2]` = `sub_227a68(this, work, 0, path)`.
`sub_224198` calls `vtable[3]` = `sub_22b5d0(this, a1, a2)` which calls `sub_22a0b8`.

`sub_227a68` 0x227a68 forwards to the inner object `this[1]` vtable `+0x10`. The inner class
(vptr 0x422650, ctor `sub_22a198`) is the media-profile parser wrapper. Its implementation
reaches `sub_233004`:
- `sub_233004` (0x233004) at 0x2330f0 calls `sub_2424e8(parser, fileobj, &state)`.
- `sub_2424e8` 0x2424e8 calls `sub_243a2c(obj+0x10, file)`.
- `sub_243a2c` 0x243a2c: `XML_ParserCreate(0,0)`, `XML_SetElementHandler(..., sub_243b8c, sub_243ba4)`,
  then loop `sub_240a18(&buf,&len,&final)` → `XML_Parse(p, buf, len, final)`; on error logs
  `"xavcIfo_MediaProfileParserImplXmlReaderBase.cpp"` line 0x29 and frees the parser.
- `sub_240a18` 0x240a18 reads via `sub_223a64` (seek/stat) and `sub_223880` (read) with an explicit
  remaining-length field `[a1+0x20]` and a “final” flag `[a1+0x24]`; the chunk size is clamped:
  `if (v10 < [a1+0x20]) v1 = v10;` (0x240aec-0x240af4) — so the parser is fed a bounded chunk.
- handlers `sub_243b8c`/`sub_243ba4` are **virtual dispatch only**:
  `(**(void**)*(userdata+8))()` and `(**(void**)(*(userdata+8)+8))()`. The concrete start/end
  element logic therefore lives in the class vtable, not in these stubs. **Not yet audited.**

Consequence: a crafted `M4ROOT/MEDIAPRO.XML` is parsed automatically when the card is mounted /
media is loaded, in the root process, with expat. This is the strongest reachability result of
this pass. Whether any attribute/value handler copies into a fixed buffer unchecked is still open.

### 1.2 Generic XML reader (call site #2)

`sub_306b34` 0x306b34: `XML_ParserCreate(0)`, `XML_SetElementHandler(sub_309838, sub_309704)`,
`XML_SetCharacterDataHandler(sub_3095bc)`, `XML_Parse(...,1)`; return 2 on parse failure, 5 on
alloc failure. `sub_3095bc` builds a `std::string` from the character data and dispatches by a
numeric key (`sub_30771c` → 0x15/0x1d/0x31 → `sub_306c84`/`sub_3073fc`/`sub_306c24`).
`sub_309838` concatenates attribute name/value strings (std::string) and calls
`sub_308994(name, 1)` / `sub_30928c(name, value)`; both use `sub_31645c` for key lookup.
This is a generic key/value settings XML (consistent with MEDIAPRO/camera settings), but the
only caller `sub_301720` has **no direct xref** (likely a vtable slot or cross-module call).
Input source is therefore **unproven**; do not count it as card-reachable yet.

### 1.3 XMP helper (call site #4)

`sub_34c48c` 0x34c48c requires `a2 > 0x11`, creates an expat parser with handlers
`sub_34b3c4`/`sub_34b424`, parses the buffer, and on `XML_ERROR_*` (code 0x23) scans backwards
for `"</rdf:Description>"`; on success returns `*a3 = base + offset`, `*a4 = len`.
The length arithmetic is guarded by `if ((unsigned)v7 < ((unsigned*)&v7)[1])` before returning.
Its only caller `sub_34c64c` is `MakeXmp` (writes an XMP packet, includes bounds checks such as
`v8 + 0x25e + v13 <= v14`). This is a still-image writer path, **not** a movie-demux path.

## 2. NRT path

- Strings 0x37a219 `*jumd@NRTz`, 0x37a22f `sony.nrt_meta.v1`, 0x37a979 `sony.nrt_meta.v1`.
  Layout is the ISO-BMFF `jumd` box (4CC `jumd`, then content type `@NRT`, then namespace),
  i.e. NRT metadata is carried inside the MP4, not in a separate XML sidecar.
- `mpr::ParseNrtFileFromMp4` 0xd1038:
  `operator new[](0x200000)`; `Fsys_Stat(path)`; `sub_30a24c(obj, path, buf, 0x200000, &len)`;
  then `sub_31c3a8(wrapper, buf, len)`; always `operator delete[]`.
  Input is the **first 2 MiB** of the named file; length is returned by the read helper, not trusted
  from the file. No overflow in this wrapper itself (allocation 0x200000, length out-param capped
  by caller, read return checked).
- `sub_31c3a8` 0x31c3a8 checks `a1 && (int)a2` then `sub_3022a0(wrapper[1], buf, len, &out, ..., 0)`
  and converts the NRT error via `NRTERRCNV::ConvToMPR2`.
- `sub_3022a0` is the NRT/KLV parser; it is **not** expat (no XML_Parse xref). Not yet audited.
- `ParseNrtFileFromMp4` has **0 xrefs** in libmpr. So this entry point is exported for another
  module or dead in this build. Live callers must be checked in the process that links libmpr.
- `mpr::stillplay::GetMovieSignatureNrtInfo` 0xeb9b8 and `GetLutNrtInfo` 0xeb898 take
  `NrtMetaWrapper&` (already parsed) and a `sidb::recordInfo`; they read fields, no file I/O.
  `_conv_gps_from_nrt_to_defstruct` 0xeb690 reads `NRTDEF::ExifGPSMetadataSet` fields into
  `DefStruct::GpsInfo`; no length-driven copy visible in the signature.

## 3. MP4 demux — located, partial audit

The MP4 SDK is statically linked (no separate libXavcMp4.so; only `libXavcMp4::Rotate`/
`CnvMatrix` are exported). Identification by 4CC compare sites (script `scan_4cc.py`):

- `ftyp`: 0x2ab8d0 (`mov w1,#0x7970; movk w1,#0x6674`) region.
- `moov`: 0x291d38/0x291d48 (`mov w5,#0x6f76; movk w5,#0x6d6f`), passed to `sub_2b2ca0`.
- `mdat`: 0x28f0f0 (`mov w5,#0x6174; movk w5,#0x6d64` then `cmp w8,w5`).
- `trak`: 0x291e2c; `tkhd` 0x28a338; `vmhd` 0x28a164; `smhd` 0x28a238; `hdlr` handlers
  0x27f170 (`vide`), 0x27f2e0 (`soun`), 0x27f978 (`subt`), 0x27fbc4 (`meta`).
- sample tables: `stsz` 0x297514/0x297598/0x297678, `stco` 0x299120, `co64` 0x299120,
  `stz2` 0x299294; `stsd` codec entries around 0x28e3d4 (`mp4v`, `encv`, `PNG `).
- open/parse API: `sub_2ead38` 0x2ead38 (`Fsys_Open`, then `Fsys_Read` into a `calloc(0x20000)` buffer
  from `sub_2ea490`), `sub_2ea088` 0x2ea088 (parse: ftyp → moov → trak chain).
- `sub_2ea088` calls `sub_2e1cac` (checks brand `0x58415643` = "XAVC"), `sub_287638`,
  `sub_2e1cec`, `sub_2e4a0c`, `sub_2e1de8`, `sub_2e4b60`. `sub_2e1cec` builds compatible-brand
  list `XAVC`, `mp42` and calls `sub_287740`; `sub_2e1de8` uses `sub_2883d0`.

Sample-size reader `sub_297468` 0x297468 (`evidence/stsz_297468.dis`):
- entry count/offset come in `a3`/`a4`; the box object holds cached counts at `[a2+0x118]`
  (0x46 words), element size at `[a2+0x110]` (0x44), etc.
- explicit guard: `if (((a4 - 1) + v3) <= [a2+0x118])` at 0x297480-0x29748c. If the requested
  range exceeds the cached count it returns 0x1000 and refills via `sub_297250`/`sub_298b38`.
- total size is computed as `v10 = (unsigned long)[a2+0x110] * a4` (0x2974a0): 32-bit count
  multiplied into 64-bit; **no 32-bit wrap** here. The loop then sums `*v7` entries into a 64-bit
  accumulator with `v9 < a4` and `v9+v3 < [a5+0x16c]` checks (0x2974c0-0x297520).
- No fixed-size array write is visible in this function; it is a cache/chunk reader, and the
  actual table storage is allocated elsewhere (not yet traced).
- The same family has a second path at 0x298b38 with additional checks:
  `if (!v9 || (v4 = [a4+0x154], v4 < v9))` → error 1; `if (v17 < v9+1)` → 0x1000, etc.

What is **not** yet done: tracing allocation of the stsz/stco/stsc tables and the avcC/hvcC
parameter-set copy (`numOfArrays`, `numNalus`, `nalUnitLength`) to a fixed destination. Those are
the classic overflow candidates and must be checked before any negative conclusion.

## 4. Answers to the required questions

1. **Is there a file-content → controlled write / control-flow chain?**
   Not demonstrated. Confirmed only that (a) card-supplied `MEDIAPRO.XML` is parsed automatically
   in the root process at load, and (b) card-supplied MP4 reaches a large in-tree demuxer with
   attacker-controlled counts. No unchecked copy or index has been proven yet. The audit is
   incomplete, so this is **not** a statement that no such bug exists.
2. **Is it enough for root?**
   If a memory-corruption primitive exists in either parser, yes: libmpr runs in the root
   bootin.elf process (init2, no setuid/seccomp per task brief), so code execution = root.
   No primitive has been found, so no root RCE is claimed.
3. **If only OOB read/DoS?**
   Also not established. DoS via malformed XML/MP4 is plausible (expat parse errors are handled;
   `XML_Parse` failure returns 0xe and frees the parser), but no crash was executed or proven.
4. **Pixel decode vs container:** the brief's distinction holds in the code: video essence decode
   is handed to hardware/CP paths (`XavcsMovieReader::_read_stream_from_file`, outband params),
   while container/metadata parsing (`sub_2ead38`/`sub_2ea088`, `sub_243a2c`, `sub_3022a0`) is
   ordinary AP user-space AArch64 in libmpr.

## 5. Confidence table

| Claim | Confidence | Basis |
|---|---|---|
| MEDIAPRO.XML is opened at media load and parsed via XML_Parse 0x95030 | high | `mpr::_Load` string/path and call chain, disasm |
| MEDIAPRO parser handlers are virtual dispatch to class vtable | high | `sub_243b8c`/`sub_243ba4` decompile |
| NRT is a `jumd` box with `sony.nrt_meta.v1`, not sidecar XML | medium-high | string layout + `ParseNrtFileFromMp4` |
| `ParseNrtFileFromMp4` is not called inside libmpr | high | kuna xrefs = 0 |
| MP4 box parser is in-tree at 0x27xxxx–0x2exxxx | high | 4CC compare sites, Fsys_Open/Read chain |
| stsz reader has a range check and 64-bit size multiply | high | 0x297468 disasm |
| Any exploitable memory corruption in MP4/XML | **unproven** | audit incomplete |

## 6. Remaining work (blocking a negative conclusion)

1. Decompile the concrete MEDIAPRO start/end element handlers (vtable of the parser state created
   by `sub_22a198`/`sub_233004`) and audit every attribute/value copy for fixed targets.
2. Trace stsz/stco/co64/stsc table allocation and the avcC/hvcC `numOfArrays`/`numNalus` copy.
3. Resolve live callers of `ParseNrtFileFromMp4` outside libmpr and audit `sub_3022a0` (NRT/KLV).
4. Resolve `sub_301720` (call site #2) caller and input source.
5. Confirm the load trigger (card insert vs. boot vs. playback) from the bootin.elf/appFw caller.

## 7. Evidence

`evidence/`:
- `decomp_key.c` — decompilation of 0x243a2c, 0x2424e8, 0x242578, 0x240a18, 0x227a68, 0x22b5d0,
  0xd1038, 0x31c3a8, 0x306b34, 0x301720, 0x34c48c, 0x34c64c, 0x297468, 0x2ead38.
- `_Load_df8a8.c` — full `mpr::_Load`.
- `xml_243a2c.dis`, `stsz_297468.dis` — raw AArch64 disassembly of the two critical routines.
- `scan_4cc.py`, `adrp_xref.py` — read-only helper scripts.
- `README.md` — index.

No files were modified outside this report directory; the binary was read only.
