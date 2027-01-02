mkdir -p out
printf 'add_executable(grow probe/grow.cpp)\ntarget_link_libraries(grow PRIVATE pickygit_core)\n' >> CMakeLists.txt
(cmake --preset release && cmake --build --preset release -- -k 0 grow) > out/grow.log 2>&1 && echo "RESULT grow built" || { echo "RESULT grow failed"; grep -A6 "error" out/grow.log | head -40; }
(ulimit -v 6000000; timeout 600 "$(find build/release -type f -name grow -perm -u+x | head -n 1)") 2>&1 | head -30
exit 0
