# z88dk classic library: 8080/GBZ80 `malloc` corrupts the free list on exact-fit allocations

## Summary

In the classic C library's allocator, `HeapAlloc`'s *use-whole-block*
path (taken whenever an allocation consumes a free block with less
than 4 bytes of excess) copies the consumed block's `next` pointer
into the lagging node's `next` pointer with a two-byte copy that is
direction-reversed on non-Z80 CPUs:

`libsrc/classic/alloc/malloc-classic/HeapAlloc_callee.asm`:

```asm
.usewholeblk
   ...
   inc de                    ; de = & block->next + 1b
   inc de
   pop hl                    ; hl = & lagger->next + 1b
   ex de,hl

IF __CPU_INTEL__ || __CPU_GBZ80__
   ld a,(hl+)                ; <-- copies the HIGH byte, then INCREMENTS
   ld (de+),a
   dec bc
ELSE
   ldd                       ; copies the HIGH byte, then DECREMENTS
ENDIF

   ld a,(hl)                 ; Z80: LOW byte at +0  (correct)
   ld (de),a                 ; Intel/GBZ80: byte at +2 (wrong)
```

The Z80 `LDD` walks the pointer high-to-low; the Intel/GBZ80
replacement walks low... upward from the high byte.  Consequences on
8080/8085 (and GBZ80) builds:

1. the lagger's `next` pointer receives a fresh **high** byte but
   keeps its **stale low byte** (which previously addressed the
   just-consumed block), and
2. one byte immediately after the lagger's `next` field is
   overwritten with the consumed block's first data byte.

For the common case (the consumed block was the last in the list,
`next = NULL`, lagger = list head) the head's `next` becomes
`0x00LL` instead of `0x0000`: a bogus pointer into page zero, where
CP/M keeps the default FCBs and the command tail.  Subsequent
allocations interpret whatever lives there as block headers: they
fail although memory is free, return blocks overlapping live
allocations, or -- when the bogus chain happens to be circular --
loop forever inside `HeapAlloc`'s list walk (100% CPU hang).

The Z80 (`-clib=z80`/`ixiy`...) builds are unaffected.

## Reproducers (no special emulator or TPA size needed)

Tested with `zcc v1-db5c1654-20260602` (docker `z88dk/z88dk:latest`)
under the tnylpo CP/M emulator; any CP/M 2.2 environment works.

* **`heapbug4.c`** (recommended): self-diagnosing.  The heap starts as
  one free block, so after any `malloc`/`free` pair the head's `next`
  field must return to its pristine value.  The program binary-searches
  the largest allocatable request, checking that invariant after every
  probe, then takes the maximum exactly.  Output observed:

  ```
  -clib=8080:  CORRUPT size=F3B5 block=0701 head.next=00FD expected=06FD
               RESULT BUG
  -clib=ixiy:  max=F407 RESULT OK
  ```

  Note the corrupted value: the expected `0x06FD` became `0x00FD` --
  rewritten high byte (the consumed block's NULL `next` high byte),
  stale low byte.  That is the faulty copy, byte for byte.

* **`heapbug3.c`**: minimal deterministic variant (search, exact
  re-fit, check, demonstrate).  On `-clib=8080` even the calibration
  loop trips the bug (`RESULT PROBEFAIL`); on `-clib=ixiy` it prints
  `RESULT OK`.

* **`heapbug.c` / `heapbug2.c`**: earlier exploration tools (an
  application-shaped allocation ladder and a single-failing-malloc
  probe with a heap-geometry sweep).  Kept for completeness; the bug
  does not require any of that machinery.

Build and run everything with `./build.sh` and `./run.sh` (expects
`docker` and a CP/M runner named `tnylpo` on PATH; edit to taste).

## Proposed fix (untested)

Replace the Intel/GBZ80 branch and the following two instructions with
an explicit descending two-byte copy that is correct on every CPU:

```asm
   ld a,(hl)                 ; high byte
   ld (de),a
   dec hl
   dec de
   ld a,(hl)                 ; low byte
   ld (de),a
```

(`BC` is dead after this point in both paths, so `LDD`'s `BC`
decrement needs no mirroring.)

`HeapFree_callee.asm` and `HeapRealloc_callee.asm` were reviewed for
sibling issues: their `__CPU_INTEL__` branches (16-bit `sub`/`adc`
reconstructions and an explicit `ldir` loop) appear correct; the
defect seems confined to `HeapAlloc`'s `.usewholeblk`.

## How this was found (application context)

LZPACK's CP/M-80 packer (z88dk `+cpm`, `-clib=8080`, full-RAM heap via
`CRT_STACK_SIZE`, window allocator that retries smaller sizes near
heap exhaustion) hung at exact, build-geometry-dependent TPA sizes
(e.g. one shipped build looped forever at `tnylpo -m 30664`, the next
at 30,594-30,599), always within bytes of its window-fit boundary --
where allocations start consuming free blocks exactly.  A memory
snapshot of the wedged machine showed the parse arrays issued *inside*
the live match window:

```
s_win  = 0x7045 size 1024     o_cost = 0x72AA size 1026   <- overlap
s_lnk  = 0x6843 size 2048     o_tlen = 0x6EA6 size 1026   <- overlap
                              o_tdist= 0x6AA2 size 1026   <- overlap
                              o_stk  = 0x669E size 1026   <- overlap
```

i.e. four perfectly chained blocks allocated straight through live
memory -- a free list whose head pointed into it with a bogus size --
and the hang's hot PC sat inside `HeapAlloc`'s own `.loop`: `malloc`
walking a circular corrupted list.  Reading the allocator source then
exposed the reversed copy above, and `heapbug4` reproduces it
deterministically without the application.
