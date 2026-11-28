#!/bin/sh
# Decompile functions containing the given VAs into re/decomp/<va>_<name>.c (read-only on the analysed project).
cd "$(dirname "$0")/../.."
G=/c/Users/Nitropc/scoop/apps/ghidra/current/support/analyzeHeadless.bat
MAXMEM=16G cmd //c "$(cygpath -w $G)" "$(cygpath -w re/ghidra_proj)" dbh -process DetroitBecomeHuman.exe -noanalysis -readOnly \
  -scriptPath "$(cygpath -w tools/ghidra)" -postScript Decompile.java "$(cygpath -w re/decomp)" "$@" > re/decomp.log 2>&1
grep -E "ERROR|Exception" re/decomp.log | head -5
