#!/bin/sh
# Build all reproducers for both CPU libraries via the z88dk docker
# image.  Outputs: hb38080.com hb3z80.com hb48080.com hb4z80.com
# (plus the exploratory heapbug.com / heapbug2.com, 8080 only).
set -eu
cd "$(dirname "$0")"

Z="docker run --rm -v $(pwd):/src -w /src z88dk/z88dk:latest"
P="-pragma-define:CRT_ENABLE_STDIO=0 -pragma-define:CLIB_OPEN_MAX=0"
P="$P -pragma-define:CRT_STACK_SIZE=1024"

$Z zcc +cpm -O3 --opt-code-size heapbug.c  -clib=8080 -o heapbug.com  $P
$Z zcc +cpm -O3 --opt-code-size heapbug2.c -clib=8080 -o heapbug2.com $P
$Z zcc +cpm -O3 --opt-code-size heapbug3.c -clib=8080 -o hb38080.com  $P
$Z zcc +cpm -O3 --opt-code-size heapbug3.c -clib=ixiy -o hb3z80.com   $P
$Z zcc +cpm -O3 --opt-code-size heapbug4.c -clib=8080 -o hb48080.com  $P
$Z zcc +cpm -O3 --opt-code-size heapbug4.c -clib=ixiy -o hb4z80.com   $P

echo "built; run ./run.sh"
