#!/bin/bash
# Compares the engine with the reference tools on random ROMs:
#   FLIPS=/path/to/flips XDELTA3=/path/to/xdelta3 tests/crosscheck.sh
set -e
cd "$(dirname "$0")/.."
dir=$(mktemp -d); trap 'rm -rf "$dir"' EXIT
python3 - "$dir" <<'P'
import random, sys
for n in range(8):
    r = random.Random(n); size = r.choice([0x40000, 0x80000, 0x100000])
    a = bytearray(r.randbytes(size)); a[size//2:size//2+size//8] = b"\xff" * (size//8)
    b = bytearray(a)
    for _ in range(r.randint(20, 400)):
        at = r.randrange(size - 600); k = r.random(); m = r.randint(1, 500)
        if k < .5: b[at:at+m] = r.randbytes(m)
        elif k < .7: b[at:at+m] = bytes([r.randrange(256)]) * m
        else: s = r.randrange(size - 600); b[at:at+m] = a[s:s+m]
    if n % 2: b += r.randbytes(r.randint(1, 0x80000))
    if n == 6: b = b[:size - 5000]
    open(f"{sys.argv[1]}/{n}.a", "wb").write(a); open(f"{sys.argv[1]}/{n}.b", "wb").write(b)
P
count=0
check() { build/core_tests apply "$1" "$2" "$dir/out"; cmp "$dir/out" "$3"; count=$((count + 1)); }
for n in 0 1 2 3 4 5 6 7; do
  a=$dir/$n.a b=$dir/$n.b
  "$FLIPS" --create --bps "$a" "$b" "$dir/p.bps" >/dev/null; check "$dir/p.bps" "$a" "$b"
  "$FLIPS" --create --bps-linear "$a" "$b" "$dir/p.bps" >/dev/null; check "$dir/p.bps" "$a" "$b"
  "$FLIPS" --create --ips "$a" "$b" "$dir/p.ips" >/dev/null; check "$dir/p.ips" "$a" "$b"
  for s in none djw lzma; do
    "$XDELTA3" -f -e -9 -S $s -s "$a" "$b" "$dir/p.xdelta"; check "$dir/p.xdelta" "$a" "$b"
    if build/core_tests apply "$dir/p.xdelta" "$b" "$dir/out" >/dev/null && cmp -s "$dir/out" "$b"; then echo "accepted a wrong source"; exit 1; fi
  done
done
echo "$count patches match the reference tools"
