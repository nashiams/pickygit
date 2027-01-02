mkdir -p out
printf 'add_executable(sound probe/sound.cpp)\ntarget_link_libraries(sound PRIVATE pickygit_core)\n' >> CMakeLists.txt
(cmake --preset release && cmake --build --preset release -- -k 0 sound pickygit) > out/sound.log 2>&1 && echo "RESULT sound built" || { echo "RESULT sound failed"; grep -A6 "error" out/sound.log | head -40; }
find build/release -type f -name pickygit -perm -u+x | head -n 1 | xargs -I{} cp {} out/pickygit-new
(ulimit -v 4000000; timeout 300 "$(find build/release -type f -name sound -perm -u+x | head -n 1)") 2>&1 | head -30
exit 0
