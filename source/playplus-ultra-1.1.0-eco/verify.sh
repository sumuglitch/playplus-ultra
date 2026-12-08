#!/bin/sh
set -eu
cd "$(dirname "$0")"
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP
CC=${CC:-clang}
{ printf '%s\n' '#define ULTRA_ECO 1' '#define ULTRA_SHORT_GRAIN_BLEND 1'; cat engine.h integration.inc ui.inc; } > "$build/play.c"
cmp "$build/play.c" play.c
"$CC" -O1 -g -DULTRA_ECO -DULTRA_SHORT_GRAIN_BLEND -fsanitize=address,undefined -fno-sanitize-recover=all test.c -lm -o "$build/test"
"$build/test"
"$CC" -O1 -g -DULTRA_SHORT_GRAIN_BLEND -fsanitize=address,undefined -fno-sanitize-recover=all compare09.c old09.c -lm -o "$build/compare"
"$build/compare"
"$CC" -O1 -g -DULTRA_SHORT_GRAIN_BLEND -fsanitize=address,undefined -fno-sanitize-recover=all compare10.c old10.c -lm -o "$build/compare10"
"$build/compare10"
"$CC" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all edge11.c old10.c -lm -o "$build/edge11"
"$build/edge11"
"$CC" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all art-test.c -o "$build/art-test"
"$build/art-test"
"$CC" -std=gnu17 -O2 -ffreestanding -fno-builtin -Ihost-stub -c play.c -o "$build/play.o"
if command -v size >/dev/null 2>&1; then size "$build/play.o"; fi
if [ "${1:-}" = benchmark ]; then
  "$CC" -O2 -DULTRA_SHORT_GRAIN_BLEND -fno-vectorize -fno-slp-vectorize benchmark11.c old10.c -lm -o "$build/benchmark"
  "$build/benchmark"
fi
