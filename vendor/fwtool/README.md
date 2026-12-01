# fwtool subsets

MIT code from the ma1co/Sony-Firmware-Tools lineage. `LICENSE.txt` preserves the
original license; no Sony assets or Python caches are included.

## FAT parser

Copied from the locally supplied ma1co/Sony-Firmware-Tools checkout, revision
`72fbdd15ddcc2d2a24ccb52cf8e84b8de98c738a` (read locally; no network used).
Only `archive/fat.py`, `io`, `util` and the `UnixFile` definition needed by FAT
are included. These modules use only Python's standard library.

Local changes: the archive initializer exposes only `UnixFile`, and `writeFat`
sorts directory entries so allocation/order no longer depend on Python hash seeds.
The importer pins UTC+8 for the historical identity image's FAT timestamps.

## CXD90201 decryption

`sony/{__init__,constants,dat,fdat}.py` are unmodified from
DavidBuchanan314/fwtool.py branch `a7iv`, commit
`a2f77d6e471ab084b5c7af85e65a5f1fe64cbfc5`, which adds `CXD90201_k0` for the
ILCE-7M5 FDAT. SHA-256:

```text
7a89bf89d71c118f31e33321aa5c72d4bd0484b4d9918e07284dd7be578d4643  sony/fdat.py
eabc7be36ce27ab77984129034d6b9f460a2db9d1e6dccbb9a105290b4bc66cb  sony/constants.py
5f5c1324649ee6c1719b14d5fc3b829741daf904c5f79da2ddcab10ef17f8d8e  sony/dat.py
```

These modules need `pycryptodomex` (or `pycryptodome`) for AES. `encrypt()` in
this revision raises `Encryption not supported`, so no repacking path is claimed.
