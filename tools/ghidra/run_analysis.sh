#!/bin/sh
# Full headless analysis of the game exe (takes a long time). Output: re/ghidra_proj, re/*.tsv
cd "$(dirname "$0")/../.."
export MAXMEM=20G
G=/c/Users/Nitropc/scoop/apps/ghidra/current/support/analyzeHeadless.bat
cmd //c "$(cygpath -w $G)" "$(cygpath -w re/ghidra_proj)" dbh -import "S:\steam\steamapps\common\Detroit Become Human\DetroitBecomeHuman.exe" \
  -scriptPath "$(cygpath -w tools/ghidra)" -postScript ExportRE.java "$(cygpath -w re)" -analysisTimeoutPerFile 14400 > re/ghidra_analysis.log 2>&1
