#!/bin/bash
build=$1
exe="$build/pickygit_unit.exe"
corpus="$USERPROFILE/.cache/pickygit-corpus"
[ -f "$exe" ] || { echo "no $exe"; exit 0; }
out="$RUNNER_TEMP/race"
mkdir -p "$out"
for round in 1 2 3 4 5 6; do
  for copy in 1 2 3 4; do
    (timeout 200 "$exe" "$corpus" "--source-file=*unit?git?*" > "$out/$round-$copy.txt" 2>&1; echo $? > "$out/$round-$copy.rc") &
  done
  wait
done
echo "runs: $(ls "$out"/*.rc | wc -l), failed: $(grep -L '^0$' "$out"/*.rc | wc -l)"
grep -h -i -E "socket|directory name|ERROR:|TEST CASE" "$out"/*.txt | sort | uniq -c | sort -rn | head -30
for f in $(grep -L '^0$' "$out"/*.rc | head -2); do echo "== ${f%.rc}.txt"; grep -B2 -A12 "ERROR" "${f%.rc}.txt" | head -40; done
heavy="$RUNNER_TEMP/heavy"
mkdir -p "$heavy"
for round in 1 2 3 4 5 6 7 8; do
  timeout 300 "$exe" --test-suite=heavy "--source-file=*start_test*" --duration=true > "$heavy/$round.txt" 2>&1
  echo $? > "$heavy/$round.rc"
done
echo "heavy start runs: $(ls "$heavy"/*.rc | wc -l), failed: $(grep -L '^0$' "$heavy"/*.rc | wc -l)"
grep -h -i -E "socket|ERROR:| s: " "$heavy"/*.txt | cut -c1-200 | sort | uniq -c | sort -rn | head -20
exit 0
