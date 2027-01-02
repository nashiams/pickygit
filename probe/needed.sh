mkdir -p out
printf 'add_executable(needed probe/needed.cpp)\ntarget_link_libraries(needed PRIVATE pickygit_core)\n' >> CMakeLists.txt
(cmake --preset release && cmake --build --preset release -- -k 0 pickygit needed) > out/needed.log 2>&1 && echo "RESULT release built" || { echo "RESULT release failed"; grep -A6 "error" out/needed.log | head -60; }
find build/release -type f -name pickygit -perm -u+x | head -n 1 | xargs -I{} cp {} out/pickygit-new
(ulimit -v 4000000; timeout 300 "$(find build/release -type f -name needed -perm -u+x | head -n 1)" probe/cases.txt) 2>&1 | head -60
exit 0
