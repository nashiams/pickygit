mkdir -p out
export CXXFLAGS=-fno-omit-frame-pointer
git worktree add -q /tmp/old 8c088feca9d6628cf539553c120b40db60d5b699
printf 'add_executable(waits probe/waits.cpp)\ntarget_link_libraries(waits PRIVATE pickygit_app pickygit_git)\nadd_executable(loops probe/loops.cpp)\ntarget_link_libraries(loops PRIVATE pickygit_app pickygit_git)\n' >> CMakeLists.txt
cmake --preset release > out/configure.log 2>&1 || tail -n 30 out/configure.log
cmake --build --preset release -- -k 0 pickygit waits loops > out/release.log 2>&1 && echo "RESULT release built" || { echo "RESULT release failed"; grep -E "error" -A6 out/release.log | head -n 60; }
(cd /tmp/old && cmake --preset release && cmake --build --preset release -- pickygit) > out/old.log 2>&1 && echo "RESULT old built" || { echo "RESULT old failed"; tail -n 20 out/old.log; }
new=$(find build/release -type f -name pickygit -perm -u+x | head -n 1); old=$(find /tmp/old/build/release -type f -name pickygit -perm -u+x | head -n 1)
(ulimit -v 8000000; timeout 300 "$(find build/release -type f -name loops | head -n 1)" probe/loops.txt) 2>&1 | tee out/loops.txt
(ulimit -v 12000000; timeout 1700 python3 probe/proof.py "$PWD/$(find build/release -type f -name waits | head -n 1)" /tmp/proof) 2>&1 | tee out/proof.txt
(ulimit -v 12000000; timeout 900 python3 probe/speed.py "$old" "$PWD/$new" /tmp/proof/tigerbeetle /tmp/speed) 2>&1 | tail -n 40
cp /tmp/speed/new.json out/ 2>/dev/null || true
(sudo apt-get install -y linux-tools-common "linux-tools-$(uname -r)" && sudo sysctl kernel.perf_event_paranoid=-1 kernel.kptr_restrict=0) > out/perf.log 2>&1 || tail -n 5 out/perf.log
for side in new old; do
  binary="$PWD/$new"; [ "$side" = old ] && binary="$old"
  rm -rf /tmp/speed/big/.git/pickygit
  (cd /tmp/speed/big && ulimit -t 300 && timeout 300 perf record -q -e cpu-clock -F 1999 --call-graph fp -o /tmp/perf.$side "$binary" < /dev/null > /dev/null 2>/tmp/perf.$side.err) || tail -n 3 /tmp/perf.$side.err
  timeout 600 perf report -i /tmp/perf.$side --stdio --no-children -g none --percent-limit 0.7 2>/dev/null | grep -v '^#' | grep -v '^$' | cut -c1-200 | sed "s/^/RESULT self $side /" | head -n 45
  timeout 600 perf report -i /tmp/perf.$side --stdio --children -g none --percent-limit 3 2>/dev/null | grep -v '^#' | grep -v '^$' | grep pickygit | cut -c1-200 | sed "s/^/RESULT with $side /" | head -n 45
done
python3 probe/verdict.py
