/*
 * heapbug2 - z88dk classic-library malloc failure-path probe
 *
 * Hypothesis (from the LZPACK forensics): a FAILING malloc(R) against a
 * free block of some exact size corrupts the free list, after which
 * later allocations are issued inside live memory.  Sequence:
 *
 *   1. waste = malloc(W)        controls the remaining free size
 *   2. keep  = malloc(1024)     a live block later allocations must
 *                               not touch
 *   3. (void)malloc(R)          the candidate corruptor -- expected
 *                               to FAIL (returns NULL)
 *   4. c1..c4 = malloc(258) x4  small allocations
 *   5. check: every c block must lie outside keep and outside the
 *      waste block, and the c blocks must not overlap each other
 *
 * Arguments: W R (decimal).  Output: block table, then RESULT
 * OK | OVERLAP ... | UNEXPECTED-FIT (malloc(R) succeeded; geometry
 * miss) | WASTEFAIL / KEEPFAIL / CFAIL (setup failures).
 *
 * Build: as heapbug.c (same CRT pragmas).
 */

#include <stdlib.h>
#include <cpm.h>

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

#define NB 6

static const char *bn[NB] = { "waste", "keep", "c1", "c2", "c3", "c4" };
static unsigned ba[NB];
static unsigned bs[NB];

/******************************************************************************/

int
main (int argc, char **argv)
{
  unsigned w = 0, r = 0;
  void *waste, *keep, *c[4];
  int i, j;

  if (argc > 1)
    w = (unsigned)atoi (argv[1]);

  if (argc > 2)
    r = (unsigned)atoi (argv[2]);

  waste = w ? malloc (w) : NULL;

  if (w && NULL == waste)
    {
      pstr ("RESULT WASTEFAIL\r\n");

      return 0;
    }

  keep = malloc (1024);

  if (NULL == keep)
    {
      pstr ("RESULT KEEPFAIL\r\n");

      return 0;
    }

  if (r && NULL != malloc (r))
    {
      pstr ("RESULT UNEXPECTED-FIT\r\n");

      return 0;
    }

  for (i = 0; i < 4; i++)
    {
      c[i] = malloc (258);

      if (NULL == c[i])
        {
          pstr ("RESULT CFAIL\r\n");

          return 0;
        }
    }

  ba[0] = (unsigned)waste;
  bs[0] = w;
  ba[1] = (unsigned)keep;
  bs[1] = 1024;

  for (i = 0; i < 4; i++)
    {
      ba[2 + i] = (unsigned)c[i];
      bs[2 + i] = 258;
    }

  for (i = 0; i < NB; i++)
    {
      pstr (bn[i]);
      pch (' ');
      phex (ba[i]);
      pch (' ');
      phex (bs[i]);
      pstr ("\r\n");
    }

  for (i = 0; i < NB; i++)
    for (j = i + 1; j < NB; j++)
      {
        unsigned a1 = ba[i], e1 = ba[i] + bs[i];
        unsigned a2 = ba[j], e2 = ba[j] + bs[j];

        if (0 == bs[i] || 0 == bs[j])
          continue;

        if (a1 < e2 && a2 < e1)
          {
            pstr ("RESULT OVERLAP ");
            pstr (bn[i]);
            pch (' ');
            pstr (bn[j]);
            pstr ("\r\n");

            return 0;
          }
      }

  pstr ("RESULT OK\r\n");

  return 0;
}
