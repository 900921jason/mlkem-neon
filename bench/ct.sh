#!/bin/sh
# Constant-time check of ref/ and opt/ across compilers and optimisation levels.
# Run inside the Docker image:  sh bench/ct.sh
SRC="kem.c indcpa.c polyvec.c poly.c ntt.c cbd.c reduce.c verify.c fips202.c symmetric-shake.c randombytes.c"
mkdir -p build/ct
printf "%-4s %-6s %-4s %s\n" impl cc opt result
for impl in ref opt; do
  files=""
  for f in $SRC; do files="$files $impl/$f"; done
  for cc in gcc clang; do
    for o in -O0 -O1 -O2 -O3 -Os; do
      bin="build/ct/$impl-$cc$o"
      $cc $o -g -march=armv8.2-a -DKYBER_K=3 -DCT_TESTING -I"$impl" $files bench/ct.c -o "$bin" || exit 1
      valgrind --error-limit=no "$bin" > "$bin.log" 2>&1
      n=$(grep -cE "depends on uninitialised|Use of uninitialised value" "$bin.log")
      if [ "$n" = 0 ]; then res="OK"; else
        where=$(grep -A3 -E "depends on uninitialised|Use of uninitialised value" "$bin.log" | grep -oE "by 0x[0-9A-F]+: [a-z_0-9]+|at 0x[0-9A-F]+: [a-z_0-9]+" | head -1 | sed 's/.*: //')
        res="LEAK ($n reports, first in $where)"
      fi
      printf "%-4s %-6s %-4s %s\n" "$impl" "$cc" "$o" "$res"
    done
  done
done

echo
echo "Positive control (bench/ct.c -DCT_SELFTEST adds a branch on a secret bit):"
for cc in gcc clang; do
  for o in -O0 -O2; do
    bin="build/ct/selftest-$cc$o"
    $cc $o -g -march=armv8.2-a -DKYBER_K=3 -DCT_TESTING -DCT_SELFTEST -Iref $(for f in $SRC; do printf ' ref/%s' $f; done) bench/ct.c -o "$bin" || exit 1
    n=$(valgrind --error-limit=no "$bin" 2>&1 | grep -cE "depends on uninitialised|Use of uninitialised value")
    printf "%-6s %-4s %s\n" "$cc" "$o" "$( [ "$n" = 0 ] && echo 'not flagged (compiler removed the branch)' || echo "flagged ($n reports)" )"
  done
done
