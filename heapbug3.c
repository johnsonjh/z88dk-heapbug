/*
 * heapbug3 - deterministic reproducer for the z88dk classic-library
 * 8080/8085/GBZ80 HeapAlloc "use whole block" free-list corruption
 *
 * In libsrc/classic/alloc/malloc-classic/HeapAlloc_callee.asm, the
 * .usewholeblk path (taken whenever an allocation consumes a free
 * block exactly, excess < 4 bytes) copies the consumed block's `next'
 * pointer into the lagging block's `next' pointer.  The Z80 build
 * uses LDD (copy high byte, DECREMENT, copy low byte: correct).  The
 * __CPU_INTEL__ / __CPU_GBZ80__ branch uses post-INCREMENT pseudo-ops
 * instead:
 *
 *     ld a,(hl+)   ; copies the HIGH byte, then INCREMENTS
 *     ld (de+),a
 *     dec bc
 *     ...
 *     ld a,(hl)    ; now reads the byte AFTER the pointer
 *     ld (de),a    ; ... and stomps the byte after the destination
 *
 * so on 8080 the lagger's next pointer keeps its STALE low byte under
 * a freshly written high byte, and one byte beyond it is overwritten.
 * For the common last-block case the result is next = 0x00LL instead
 * of NULL: the free list now points into page zero, and subsequent
 * allocations interpret command-tail bytes as block headers -- they
 * return overlapping or wild blocks, or loop forever when the bogus
 * chain is circular (observed as a 100% CPU hang inside HeapAlloc's
 * .loop in a real application).
 *
 * This program triggers the path deterministically:
 *
 *   1. binary-search the largest allocatable size X
 *   2. p = malloc(X); free(p)             (heap back to one block)
 *   3. p = malloc(X)                      (exact fit -> usewholeblk)
 *   4. inspect the heap head's next field:
 *        correct:  0x0000 (free list empty; everything is allocated)
 *        8080 bug: 0x00LL (LL = consumed block's address low byte)
 *   5. demonstrate the consequence: q = malloc(64) must fail (no
 *      memory is free), but on the corrupted list it may "succeed"
 *      with a wild pointer.
 *
 * Output: "X=nnnn p=hhhh head.next=hhhh q=hhhh RESULT ..." with
 * RESULT BUG on corruption, RESULT OK otherwise.
 *
 * Build (same CRT configuration as the application that hit this):
 *
 *   zcc +cpm -O3 --opt-code-size heapbug3.c -clib=8080 -o hb38080.com \
 *     -pragma-define:CRT_ENABLE_STDIO=0 \
 *     -pragma-define:CLIB_OPEN_MAX=0 \
 *     -pragma-define:CRT_STACK_SIZE=1024
 *
 * -clib=8080 shows RESULT BUG; -clib=ixiy (Z80, LDD path) RESULT OK.
 * Runs on any CP/M 2.2 (or emulator); no special TPA size is needed.
 */

#include <stdlib.h>
#include <cpm.h>

/* the classic library's default heap object (malloc.asm: EXTERN _heap);
   MAHeapAlloc steps two bytes in, so the head `next' field is at +2 */
extern unsigned char heap[];

/******************************************************************************/

static void
pch (int c)
{
  (void)bdos (2, c);
}

static void
pstr (const char *s)
{
  while (*s)
    pch (*s++);
}

static void
phex (unsigned v)
{
  static const char hx[] = "0123456789ABCDEF";

  pch (hx[(v >> 12) & 15]);
  pch (hx[(v >> 8) & 15]);
  pch (hx[(v >> 4) & 15]);
  pch (hx[v & 15]);
}

/******************************************************************************/

int
main (void)
{
  unsigned lo = 16, hi = 0xfff0, x;
  unsigned headnext;
  void *p, *q;

  /* 1: largest allocatable size, by binary search (failing requests
     only walk the list read-only; they cannot corrupt it) */
  while (hi - lo > 1)
    {
      unsigned mid = lo + (hi - lo) / 2;

      p = malloc (mid);

      if (NULL != p)
        {
          free (p);
          lo = mid;
        }
      else
        hi = mid;
    }

  x = lo;

  /* 2 + 3: allocate the whole arena exactly -> .usewholeblk */
  p = malloc (x);

  if (NULL == p)
    {
      pstr ("RESULT PROBEFAIL\r\n");

      return 0;
    }

  free (p);
  p = malloc (x);

  if (NULL == p)
    {
      pstr ("RESULT REFAIL\r\n");

      return 0;
    }

  /* 4: the head next field must now be NULL */
  headnext = heap[2] | ((unsigned)heap[3] << 8);

  /* 5: nothing is free, so this must fail cleanly */
  q = malloc (64);

  pstr ("X=");
  phex (x);
  pstr (" p=");
  phex ((unsigned)p);
  pstr (" head.next=");
  phex (headnext);
  pstr (" q=");
  phex ((unsigned)q);

  if (0 != headnext || NULL != q)
    pstr (" RESULT BUG\r\n");
  else
    pstr (" RESULT OK\r\n");

  return 0;
}
