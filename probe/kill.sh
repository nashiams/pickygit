sudo apt-get update -qq > /dev/null && sudo apt-get install -y -qq ccache > /dev/null
export CMAKE_CXX_COMPILER_LAUNCHER=ccache CCACHE_BASEDIR="$RUNNER_TEMP"
mkdir -p out
(ulimit -v 14000000; timeout 3300 python3 probe/kill.py "$1") > out/kill.txt 2>&1
grep "RESULT" out/kill.txt | sort | cut -c1-400; grep -c "RESULT" out/kill.txt | sed "s/^/RESULT kill rows /"; grep -A12 "Traceback\|Error" out/kill.txt | head -40 | sed "s/^/RESULT err /"
exit 0
