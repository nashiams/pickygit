mkdir -p out/gate
sudo apt-get update -qq > /dev/null && sudo apt-get install -y -qq ccache > /dev/null
export CMAKE_CXX_COMPILER_LAUNCHER=ccache CCACHE_BASEDIR="$RUNNER_TEMP"
(ulimit -v 14000000; timeout 3300 python3 tools/gate/gate.py --only mutants --mutants changed --base b90775ec11ee3838d6f8e463783bde0900df5b33 --shard "1/2" --out out/gate) > out/gate.txt 2>&1 && echo "RESULT shard 1 green" || echo "RESULT shard 1 not green"
grep -v "^ *$" out/gate.txt | tail -n 40 | cut -c1-400 | sed "s/^/RESULT m1 /"
exit 0
