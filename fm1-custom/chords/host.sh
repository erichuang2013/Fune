#!/bin/bash
# chords on the computer, no hardware: host.sh test | host.sh rec OUTDIR   (needs gcc, Pillow, Noto Sans CJK; ffmpeg for rec)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; cd "$H/../.."; T=build/chords_host; mkdir -p $T
GEN=build/fm1/gen; [ -f $GEN/ui_fonts.h ] || { echo "run platforms/fm1hw/build.sh first"; exit 1; }
python3 "$H/gen_songs.py" $T/bc_songs.h >/dev/null
python3 "$H/gen_font.py" "$H/chords.c" $T/bc_font.h $T/bc_songs.h
D="$(python3 -I tools/kbuild.py fm1 defines)"; S="$(python3 -I tools/kbuild.py fm1 sources | tr ' ' '\n' | grep -v fm1_rt.c)"
I="-I$T -I$H -Isrc -Isrc/ui -Ithird_party/pendel-dsp -I$GEN -Isdk"
if [ ! -f $T/libcore.a ] || [ -n "$REBUILD" ]; then
  rm -rf $T/o; mkdir -p $T/o
  for f in $S platforms/fm1hw/fm1_official.c; do gcc -O2 -w $D $I -c $f -o $T/o/$(basename $f .c).o; done
  for p in epiano acid ensemble vector; do gcc -O2 -w $D $I -Iextern/fune-plugins/$p -Dkreisel_plugin=kplug_$p -c extern/fune-plugins/$p/$p.c -o $T/o/plug_$p.o; done
  rm -f $T/libcore.a; ar rcs $T/libcore.a $T/o/*.o
fi
case "$1" in
test) gcc -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers $D $I "$H/chords.c" "$H/chords_test.c" $T/libcore.a -lm -o $T/test; ASAN_OPTIONS=detect_leaks=0 $T/test ;;
rec) gcc -O2 -w $D $I "$H/chords.c" "$H/chords_rec.c" $T/libcore.a -lm -o $T/rec; mkdir -p "$2"; $T/rec "$2" "${3:-demo}" $4 ;;
esac
