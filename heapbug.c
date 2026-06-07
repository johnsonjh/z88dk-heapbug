/*
 * heapbug - z88dk classic-library heap overlap reproducer
 *
 * Replicates the allocation choreography of LZPACK's CP/M-80 packer
 * (z88dk +cpm, sccz80, classic library, full-RAM heap via the
 * CRT_STACK_SIZE pragma) and then checks the live blocks for overlap.
 *
 * Sequence, exactly as in the application that uncovered the bug:
 *
 *   1. window probe: for winsz in 16384,8192,...,1024:
 *        a = malloc(winsz); b = malloc(2 * winsz);     [window + chains]
 *        on success additionally probe r = malloc(1544) and free(r);
 *        on any failure free the partial allocations and halve.
 *   2. parse block: for blk in 512,256,128:
 *        c1..c4 = malloc((blk + 1) * 2) each; on failure free all
 *        four and halve.
 *
 * On specific near-exhaustion heap geometries malloc hands out
 * OVERLAPPING blocks in step 2 (observed: the four step-2 blocks
 * issued inside the still-allocated step-1 window after the probe
 * free), which the application then scribbles over itself with.
 *
 * The available heap is controlled WITHOUT any emulator patch by an
 * optional command-line byte count, allocated first and kept, so a
 * stock CP/M 2.2 system or stock tnylpo can sweep geometries:
 *
 *   heapbug          no waste block (geometry from the TPA alone)
 *   heapbug 2345     waste 2,345 bytes of heap first
 *
 * Output: one line per live block ("name addr size"), then either
 * "RESULT OK", "RESULT NOFIT" / "RESULT DPFAIL" (clean refusals), or
 * "RESULT OVERLAP <x> <y>" naming an overlapping pair -- the bug.
 *
 * Build (mirrors the application's exact CRT configuration):
 *
 *   zcc +cpm -O3 --opt-code-size heapbug.c -clib=8080 -o heapbug.com \
 *     -pragma-define:CRT_ENABLE_STDIO=0 \
 *     -pragma-define:CLIB_OPEN_MAX=0 \
 *     -pragma-define:CRT_STACK_SIZE=1024
 *
 * (-clib=ixiy reproduces as well at its own geometries.)
 */

#include <stdlib.h>
#include <cpm.h>

/******************************************************************************/

static void
pch (int c)
{
  (void)bdos (2, c);
}

/******************************************************************************/

static void
pstr (const char *s)
{
  while (*s)
    pch (*s++);
}

/******************************************************************************/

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

#define NBLK 6

static const char *bname[NBLK] = { "win", "lnk", "c1", "c2", "c3", "c4" };
static unsigned baddr[NBLK];
static unsigned bsize[NBLK];

/******************************************************************************/

static void
report (void)
{
  int i;

  for (i = 0; i < NBLK; i++)
    {
      pstr (bname[i]);
      pch (' ');
      phex (baddr[i]);
      pch (' ');
      phex (bsize[i]);
      pstr ("\r\n");
    }
}

/******************************************************************************/

int
main (int argc, char **argv)
{
  unsigned waste = 0;
  unsigned winsz;
  unsigned blk = 0;
  void *win = NULL;
  void *lnk = NULL;
  void *c[4];
  int i, j;

  c[0] = c[1] = c[2] = c[3] = NULL;

  if (argc > 1)
    waste = (unsigned)atoi (argv[1]);

  if (waste)
    {
      void *w = malloc (waste);

      if (NULL == w)
        {
          pstr ("RESULT WASTEFAIL\r\n");

          return 0;
        }
    }

  /* step 1: the window probe ladder */
  for (winsz = 16384; winsz >= 1024; winsz >>= 1)
    {
      win = malloc (winsz);
      lnk = malloc (winsz * 2);

      if (win && lnk)
        {
          void *r = malloc (1544);

          if (NULL == r)
            {
              free (win);
              free (lnk);
              win = NULL;
              lnk = NULL;

              continue;
            }

          free (r);

          break;
        }

      if (win)
        free (win);

      if (lnk)
        free (lnk);

      win = NULL;
      lnk = NULL;
    }

  if (NULL == win)
    {
      pstr ("RESULT NOFIT\r\n");

      return 0;
    }

  /* step 2: the parse-block ladder */
  for (blk = 512; blk >= 128; blk >>= 1)
    {
      unsigned s = (blk + 1) * 2;

      for (i = 0; i < 4; i++)
        c[i] = malloc (s);

      if (c[0] && c[1] && c[2] && c[3])
        break;

      for (i = 0; i < 4; i++)
        {
          if (c[i])
            free (c[i]);

          c[i] = NULL;
        }
    }

  if (NULL == c[0])
    {
      pstr ("RESULT DPFAIL\r\n");

      return 0;
    }

  baddr[0] = (unsigned)win;
  bsize[0] = winsz;
  baddr[1] = (unsigned)lnk;
  bsize[1] = winsz * 2;

  for (i = 0; i < 4; i++)
    {
      baddr[2 + i] = (unsigned)c[i];
      bsize[2 + i] = (blk + 1) * 2;
    }

  report ();

  for (i = 0; i < NBLK; i++)
    for (j = i + 1; j < NBLK; j++)
      {
        /* [a1, a1+s1) intersects [a2, a2+s2)? (no 16-bit wrap: each
           end stays below the stack, well under 0xFFFF) */
        unsigned a1 = baddr[i], e1 = baddr[i] + bsize[i];
        unsigned a2 = baddr[j], e2 = baddr[j] + bsize[j];

        if (a1 < e2 && a2 < e1)
          {
            pstr ("RESULT OVERLAP ");
            pstr (bname[i]);
            pch (' ');
            pstr (bname[j]);
            pstr ("\r\n");

            return 0;
          }
      }

  pstr ("RESULT OK\r\n");

  return 0;
}
