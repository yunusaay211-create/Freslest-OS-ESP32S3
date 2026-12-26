#!/bin/bash
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
src="$root/OS/freslest/src/freslest"
jpg="$root/OS/components/TJpgDecoder/src"
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
gcc -O1 -fsanitize=address -fno-pie -I"$jpg" -c "$jpg/tjpgd.c" -o "$temp/jpeg.o"
g++ -std=c++17 -O1 -Wall -Wextra -fsanitize=address -fno-pie -no-pie -I"$jpg" -I"$src" "$root/tests/movie/check.cpp" "$temp/jpeg.o" -o "$temp/check"
ASAN_OPTIONS=detect_leaks=0 "$temp/check" "$@"
