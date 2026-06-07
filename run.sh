#!/bin/sh
# Run the deterministic reproducers under a CP/M runner (default:
# tnylpo on PATH; set CPM to override, e.g. CPM="cpm").
set -eu
cd "$(dirname "$0")"

CPM="${CPM:-tnylpo -n}"

echo "== heapbug4 -clib=8080 (expect CORRUPT + RESULT BUG) =="
$CPM hb48080.com || :
echo
echo "== heapbug4 -clib=ixiy (expect RESULT OK) =="
$CPM hb4z80.com || :
echo
echo "== heapbug3 -clib=8080 (expect PROBEFAIL or BUG) =="
$CPM hb38080.com || :
echo
echo "== heapbug3 -clib=ixiy (expect RESULT OK) =="
$CPM hb3z80.com || :
