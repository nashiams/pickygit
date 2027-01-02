set -u
command -v timeout > /dev/null || timeout() { shift; "$@"; }
mkdir -p out
timeout 2400 cmake --preset check > out/configure.txt 2>&1; configure=$?
timeout 2400 cmake --build --preset check -- -k 0 > out/build.txt 2>&1; build=$?
grep -nE 'error|FAILED:|undefined reference|unresolved' out/build.txt | cut -c1-260 | head -80
binary=build/check/pickygit; [ -f "$binary.exe" ] && binary=$binary.exe
unit=build/check/pickygit_unit; [ -f "$unit.exe" ] && unit=$unit.exe
if [ ! -f "$binary" ] || [ ! -f "$unit" ]; then echo "RESULT $(uname -s) configure=$configure build=$build"; exit 0; fi
echo "== the agent's terminal tests"
timeout 900 ctest --test-dir build/check -R '^pty\.(agent|saves|messages|editor)' -j 2 --output-on-failure > out/pty.txt 2>&1; pty=$?
tail -60 out/pty.txt
echo "== the whole quick set"
timeout 1800 ctest --preset check > out/ctest.txt 2>&1; ctest=$?
grep -aE 'Failed|tests passed|ERROR:|TEST CASE|values:|CHECK\(' out/ctest.txt | cut -c1-260 | head -120
echo "== how long the files with a failing write take"
grep -aE 'Test +#[0-9]+: (unit\.(agent|session|app|apply\.crash)\.|bin\.errors|pty\.(saves|messages))' out/ctest.txt | cut -c1-120
echo "== played"
timeout 900 "$(command -v python3 || command -v python)" -X utf8 -B "$RUNNER_TEMP/probe/play.py" "$binary" ~/.cache/pickygit-corpus "$PWD/build/played" > out/played.txt 2>&1; played=$?
cat out/played.txt
find tests -name '*.received.*' -exec cp --parents {} out/ \; 2> /dev/null
echo "RESULT $(uname -s) configure=$configure build=$build pty=$pty ctest=$ctest played=$played"
