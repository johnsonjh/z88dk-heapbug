/*
 * heapbug4 - self-diagnosing reproducer for the z88dk classic-library
 * 8080/8085/GBZ80 HeapAlloc free-list corruption (see heapbug3.c for
 * the faulty instruction sequence in HeapAlloc_callee.asm).
 *
 * The heap starts as a single free block, so after ANY malloc(p) /
 * free(p) pair the free list must return to its pristine state: the
 * head's `next' field again holds the original block address.  This
 * program binary-searches the largest allocatable request, and after
 * every probe pair compares the head's `next' field with the pristine
 * value.  The Z80 library passes every iteration; the 8080 library
 * corrupts the pointer on the first probe pair that consumes the
 * block exactly (the .usewholeblk path), and the program reports the
 * corrupting request size, the block address, and the bogus pointer
 * (stale low byte under a rewritten high byte).
 *
 * Output per failure:
 *   CORRUPT size=nnnn block=hhhh head.next=hhhh expected=hhhh
 *   RESULT BUG
 * or, when every iteration and a final exact re-fit stay clean:
 *   RESULT OK
 *
 * Build for both libraries (only the CPU library differs):
 *
 *   zcc +cpm -O3 --opt-code-size heapbug4.c -clib=8080 -o hb48080.com \
 *     -pragma-define:CRT_ENABLE_STDIO=0 \
 *     -pragma-define:CLIB_OPEN_MAX=0 \
 *     -pragma-define:CRT_STACK_SIZE=1024
 *   zcc +cpm ... -clib=ixiy -o hb4z80.com ...
 *
 * Runs on any CP/M 2.2 system or emulator; no TPA tuning is needed.
 * Expected: -clib=ixiy RESULT OK, -clib=8080 RESULT BUG.
 */

#include <stdlib.h>
#include <cpm.h>

/* the classic library's default heap (malloc.asm: EXTERN _heap); the
   allocator's list walk starts at the `next' field two bytes in */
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

static unsigned
headnext (void)
{
  return (unsigned)heap[2] | ((unsigned)heap[3] << 8);
}

/******************************************************************************/

int
main (void)
{
  unsigned lo = 16, hi = 0xfff0;
  unsigned pristine = headnext ();
  void *p;

  while (hi - lo > 1)
    {
      unsigned mid = lo + (hi - lo) / 2;
      unsigned after;

      p = malloc (mid);

      if (NULL != p)
        {
          free (p);
          lo = mid;
        }
      else
        hi = mid;

      after = headnext ();

      if (after != pristine)
        {
          pstr ("CORRUPT size=");
          phex (mid);
          pstr (" block=");
          phex ((unsigned)p);
          pstr (" head.next=");
          phex (after);
          pstr (" expected=");
          phex (pristine);
          pstr ("\r\nRESULT BUG\r\n");

          return 0;
        }
    }

  /* the searched maximum, taken exactly: the .usewholeblk path */
  p = malloc (lo);

  if (NULL == p)
    {
      pstr ("RESULT REFAIL size=");
      phex (lo);
      pstr ("\r\n");

      return 0;
    }

  if (0 != headnext ())
    {
      pstr ("CORRUPT exact size=");
      phex (lo);
      pstr (" block=");
      phex ((unsigned)p);
      pstr (" head.next=");
      phex (headnext ());
      pstr (" expected=0000\r\nRESULT BUG\r\n");

      return 0;
    }

  pstr ("max=");
  phex (lo);
  pstr (" RESULT OK\r\n");

  return 0;
}
