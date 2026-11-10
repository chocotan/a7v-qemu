# A7M5 native proxy → functional LCD

This is the bounded display implementation for the original shooting main UI and MENU. It copies the original selected proxy bitmap under its real reference/read lease and the software GPE mutex. Functional mode associates that private copy with the actual original OSAL allocation and Dataflow receive instance, publishes it to explicitly reserved LCD RAM, independently rereads the bytes, then invokes the actual registered original completion once.

**No VM has been run for this implementation. Original AP consumption, native LCD pixels, main/MENU screenshots, and continuous original UI updates remain unverified.** Host fixtures and the AArch64 build are separate evidence in `runtime/research/display-build/validation.json`. The previous investigation stays unchanged in `runtime/research/frame-consumer/`.

## Build and install

From the project root:

```bash
make -C source/display all
PYTHONDONTWRITEBYTECODE=1 python3 tests/display/run.py
```

Both DSOs are built into `runtime/research/display-build/`, against the original guest glibc 2.31 libraries. The UI DSO in that directory includes the added shared-raster/progress API; the older 109040-byte UI DSO does not supply it. The display DSO has a `DT_NEEDED` dependency on `liba7m5-ui.so` and `$ORIGIN` runpath. Its imports are checked for guest glibc compatibility.

Use [display.h](display.h). The caller supplies **all** RAM ranges, DMM ranges and a distinct, exclusive, page-aligned LCD reservation. There is no default physical address, environment override, DTB change, physical disk, or SD access. The LCD range must lie inside RAM, must not overlap any DMM range, and must have at least three pages: header plus two pixel slots. Slot capacity is half the remaining reservation, rounded down to pages and capped at 64 MiB. A real frame must fit its slot. The first publication requires a zero 112-byte header; a nonzero prior reservation is rejected rather than silently cleared.

Install sequence, under the caller's quiescent startup boundary:

1. Load the original libgpe/libObj/Dataflow libraries with `RTLD_NOW` and install the updated UI/GPE backend first.
2. Load `liba7m5-display.so` with `RTLD_NOW` (late `dlopen` is supported). Call `a7m5_display_install(profile, obj_handle, dataflow_handle)` before the original producer/receiver threads execute the affected code.
3. Retain the display handle until **successful** uninstall. The implementation also retains original libObj/Dataflow/OSAL handles and a UI lifecycle pin.
4. For shutdown, first stop/join callers and call `a7m5_display_thread_leave()` on any producer/receiver thread that stops between hook boundaries. Then uninstall display, then uninstall GPE. A bound native message that never reached the original receiver remains outstanding and makes detach refuse; it is never silently cancelled or freed by this API.

Return 0 means installed/restored successfully. Return 5 means rejection. Return 6 means patch protection/unmapping/resource recovery is incomplete: retain the DSOs, original handles and process state, keep callers stopped, and retry recovery. GPE uninstall refuses while the display lifecycle pin exists. Code patches use temporary RW pages followed by original RX protection, AArch64 cache synchronization, and bounded near BL trampolines; they do not change original files or create RWX mappings.

Two explicit modes:

| mode | patches | behavior |
| --- | --- | --- |
| `A7M5_DISPLAY_OBSERVER` | two prepare BLs and original DrawFinish call | Synchronous original proxy copy and actual LCD RAM publication. Original sends/completion remain unchanged. **Does not unblock VDT** and cannot promise continuous UI updates. |
| `A7M5_DISPLAY_FUNCTIONAL_LCD` | observer hooks plus sender, receiver-free handoff and processor call | Retires only a fully bound nonempty command1 after actual LCD copy/readback. Other commands, original receiver, original OSAL free and Dataflow Clear retain their original execution. |

There is no `osal_snd_msg`, `dlsym`, constructor or general syscall interposer exported by this DSO. In particular, **late loading does not rely on global ELF symbol precedence**. A passive IPC observer that has replaced the guarded sender GOT will cause rejection; remove that observer for this combination.

Native integration found that reopening the already loaded Dataflow DSO with `RTLD_NOW|RTLD_NOLOAD` leaves its unused free/size imports at the original lazy PLT. Only those two imports may also equal `dataflow base+31260`: the generator checks each exact JUMP_SLOT symbol, original on-disk GOT value and the complete 32-byte original PLT entry, and runtime checks retain the full original RX/file identity. All other targets are rejected. The consumer invokes the independently validated original OSAL function entries; it does not redirect the lazy GOT. The original v14–v16 rejections remain evidence, not successful installs.

## Real producer lease and GPE barrier

The transferred [frame_consumer.c](frame_consumer.c) retains the original investigation's copy algorithm, with an additional production `readable(bits, bytes)` validation. Its native binding validates all original ELFs, RX mappings, original byte pins and bitmap vptr before using version-specific addresses.

Original `prepare(self, record*)` is called at `libObj+102c80` and `+102fe4`, with `X0=self`, `X1=record*`, and an original bool in W0. The wrappers return that original W0 on **every** path. On original true, capture remains in that producer strand, while the original proxy/resource owner still holds its external DMM allocation. No native bitmap or DMM resource reference survives the copy; the asynchronous ticket holds only a private pixel allocation and scalar identities.

The separate patch at `libObj+10182c` records the real `GRM_gpermDrawFinish +1107a8` result. Capture additionally requires an advanced **successful software Flush counter**, an advanced successful-worker counter, idle workers, and a clear first-failure latch. The native UI counters are updated only after `a7m5_ui_submit` returns successfully, including original SendDrawComp success. `a7m5_ui_progress_wait` waits up to 1000 ms for active workers to finish; it does not manufacture a Flush or clear a failure. The original GpermFinish path uses Flush; missing/failed/mismatched barriers reject capture.

Copy order is original AddRef → original ReadLock(0) → shared actual software-GPE raster mutex → validate allocated geometry/format/row/physical/size and readable bits → memcpy → unlock raster → original ReadUnlock → original Release. Failed copy/cleanup does not publish frame metadata or a ticket. GRM format1 is RGBA4444/2B; unknown formats and empty records are rejected. This proxy is not the GUI on-bitmap; the GUI framebuffer semaphore is never used as its lease.

## Original message identity and ABI

Original evidence is in `runtime/research/display-build/` and the historical frame-consumer report. Immutable identities/pins are in [abi.json](abi.json). Whole mapped RX is compared to the fixed original file, with inode/device/file-offset identity, original anchor and RX/non-W mapping checks. Build guards also check the original appFw SHA; appFw is not patched or loaded by this DSO.

| hook / original ABI | machine contract |
| --- | --- |
| `libObj+107f08` | Original `osal_snd_msg(W0=destination, X1=allocation)` call; the two arguments are reverified against complete `libosal_uipc+62e0` machine code. Only W0/X1 are input operands; X2 is overwritten at the entry. |
| `dataflowInfraFramework+35410` | Original `osal_free_msg(W0=queue, X1=allocation)` call, with X21 holding the DataflowInfraMsg being filled by ReceiveASync. The veneer adds X2=X21 for the private wrapper, then calls the original two-argument free exactly once. |
| `libObj+1050c8` | Original internal processor call: X0=processor, X1=the GetMsg stack copy, W2=`828808e1`; X20 still holds the caller's DataflowInfraMsg from `104f24`. The veneer carries X20 as private X3. Original processor `1054a0` is void, consumes its object/body, and overwrites W2 for command dispatch; the original three call arguments are preserved for passthrough commands. Full bounded processor machine evidence is retained. |

The original ReceiveASync path **copies** the OSAL body into `DataflowInfraMsg+18` and then frees the native allocation at `35410`. Bare internal command1 becomes type2, size40; command2 becomes type2, size16. The original GetMsg may Clear that object before the processor sees its stack body. Reading a pointer from the processor body would therefore be incorrect.

The implementation binds `(producer TLS ticket, epoch, full 24B record, scalar owner, actual native allocation pointer)` **before** forwarding the original send. Before original free, it verifies the type2 Dataflow object/vptr, exact size, original source/destination `828808e1`, and equality between the owned native body and the actual copied Dataflow bytes. The allocation's binding is removed and its map reference becomes a receiver reference associated with that Dataflow object and epoch. The subsequent processor must match that actual receiver handoff and its copied body. Record/physical equality is only a consistency check; there is no record-based lookup or guessed epoch. Reused allocation addresses after free are allowed only through a new binding/epoch.

The sender keeps its own ticket reference across the real send return. Receiver consumption waits until that send is known successful. A receiver may copy/free the original message before the sender returns without freeing the private ticket. Send failure wakes the receiver, rejects completion and releases the sender/map references. Rejected-source/size/copy branches remove any known bound private reference **before** original free, so no stale native-pointer binding remains. This code never frees a native message on send failure or on behalf of the original receiver.

## Legal completion and actual LCD storage

Only processor command1 is replaced in functional mode. Command2 first executes the original processor and setter (`105548 → 107230`), then the installed callback at processor+20 must equal original `libObj+107fe4`. This registration generation is recorded from the actual received command2; messages transferred before registration cannot become valid later. Other commands continue through the original processor.

A valid command1 requires its allocation/receiver epoch, successful send/free, current original command2 registration, current processor callback, full record, source and scalar owner. No pixels, unknown record, duplicate/expired message, wrong source, callback mismatch, send/free failure, latched GPE failure or LCD I/O failure produces done.

LCD RAM has a 4096-byte header page and two equal pixel slots. The writer:

1. Marks sequence odd, copies the private original-proxy bytes to the inactive slot.
2. Independently remaps the actual slot read-only, compares **all** bytes and SHA256 with the private source, and releases both pixel mappings.
3. Publishes `M5LCD001`, epoch, original bitmap/physical, real width/height/row/format, slot physical address, byte count and digest; sequence becomes the next even value.
4. Independently remaps/rechecks stable metadata and releases mappings. An unmap failure is retained for cleanup/recovery, with no done.
5. Frees the private pixel lease, marks the ticket retired, checks the original global registered callback/owner (`330748=103228`, `330750=ticket owner`), and calls **only** registered `107fe4` once. Completion stats increment after actual callback return. No core lock is held during this call, so original callback reentry can prepare/send the next epoch.

`107fe4` releases the already-acquired VDT semaphore `330740` and invokes its real registered manager callback. **`1072dc` is never called**: bypassing original InternalCmdUpdate send did not acquire its private semaphore. The implementation also does not synthesize pin messages, CP geometry, a ready notification or a global screen object.

This is an explicit functional OSD LCD contract, preserving the original proxy pixel content. It does not validate Sony physical LCD scanout, CP composition or final MP output. Dataflow colorformat=0 and read-orientation=1 are recorded separately from GRM format1; there is no conversion to an invented physical ASIC layout.

## Read pixels independently

Capture exactly the explicitly reserved LCD RAM region using the parent's existing RAM-read mechanism, then:

```bash
python3 source/display/read_lcd.py reservation.bin "$LCD_PHYSICAL_BASE" main.png
```

`LCD_PHYSICAL_BASE` must be the actual value used in the profile. The reader checks a stable even header before/after the actual slot read, reservation/slot identity, native stride/dimensions, and SHA256 before encoding those read bytes. It preserves original alpha and skips row padding. It does not render text, draw a camera UI, scale a guessed geometry or generate replacement pixels. The caller must distinguish an observer snapshot from a completed functional sink submission.

## Validation and remaining limits

The consolidated validation covers optimized and ASan/UBSan builds, original-file positive/corruption/wrong-identity guards, AArch64/glibc linkage and existing GPE regression. Host cases include two identical records with the same reused allocation/physical and different epochs; duplicate/expired/unregistered/wrong-source/record/callback/owner rejection; send failure before and after receiver transfer; actual concurrent references; real original-wrapper free handoff with overwritten original body; malformed sizes; callback reentry; no done on failed pixel readback or unmap; zero private references/maps at fixture teardown; original code/RX restoration after a protection failure. Existing UI native progress/shared-mutex/lifecycle pin is also tested. The host LCD fixture contains deliberately nonuniform bytes and row padding; an independent Pillow decoder checks the resulting PNG. It is labeled `host-lcd-fixture.png`, never an original firmware screenshot.

There is no VM, no original AP call execution, no native install execution and no original main/MENU picture in this delivery. Actual im/DMM/CameraBackground startup, GPE requested formats and original AP continuous consumption remain integration gates owned by the main session. Strictly rejected zero command1 control records may expose an original startup dependency; they are not acknowledged without pixels. If that occurs, retain the original evidence and use observer mode while resolving the exact source contract. Do not lift any source/build/host result to original guest/AP/LCD success.
