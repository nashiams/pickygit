if ! command -v timeout > /dev/null; then timeout() { shift; "$@"; }; fi
: gtimeout
mkdir -p out
cmake --preset check > out/configure.log 2>&1 && echo "RESULT configure passed" || { echo "RESULT configure failed"; tail -n 30 out/configure.log; }
timeout 3000 cmake --build --preset check -- -k 0 > out/build.log 2>&1 && echo "RESULT build passed" || { echo "RESULT build failed"; grep -cE "error:|error C[0-9]|error LNK" out/build.log; grep -E "error:|error C[0-9]|error LNK" out/build.log | sort -u | head -n 120; }
(ulimit -t 1200; timeout 1500 ctest --preset check > out/test.log 2>&1) && echo "RESULT tests passed" || { echo "RESULT tests failed"; grep -E "tests passed|\*\*\*|ERROR:|CHECK|values:|^  +[^ ].*==" out/test.log | grep -v "Not Run" | head -n 300; }
mkdir -p out/received; find . -path ./build/check/vcpkg_installed -prune -o -name "*.received.*" -print | while read -r f; do mkdir -p "out/received/$(dirname "$f")"; cp "$f" "out/received/$f"; done; echo "RESULT received $(find out/received -type f | wc -l)"
for f in $(find build/check/mirror -path "*received*" -type f 2>/dev/null); do mkdir -p "out/mirror/$(dirname "${f#build/check/mirror/}")"; cp "$f" "out/mirror/${f#build/check/mirror/}"; done; echo "RESULT mirror $(find out/mirror -type f 2>/dev/null | wc -l)"
