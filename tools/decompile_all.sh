#!/bin/sh
# Decompile every extracted Scaleform movie (extract/gfx/<M>/*.gfx) to extract/as3/<M>/ with FFDec (needs Java).
cd "$(dirname "$0")/.."
for f in extract/gfx/*/*.gfx; do
  n=$(basename "$(dirname "$f")"); case $n in MENU_ARTWORKS*) continue;; esac
  m=$(basename "$f" .gfx); out=extract/as3/$n; [ "$m" != "$n" ] && out=extract/as3/$n/$m
  [ -d "$out/scripts" ] && continue
  "$HOME/scoop/apps/temurin21-jdk/current/bin/java.exe" -jar "$(cygpath -w ~/scoop/apps/ffdec/current/ffdec.jar)" -format script:as -export script "$(cygpath -w "$out")" "$(cygpath -w "$f")" > /dev/null 2>&1 || echo "fail $f"
done
echo done
