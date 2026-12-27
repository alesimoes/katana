#!/bin/sh
# Stand-in for UnrealEditor-Cmd and Build.sh in tools/tooltest/game.sh: it logs its arguments in $FAKE_LOG and prints log lines
# in the form described by the engine's documentation. No real engine was available to compare them with.
# FAKE_MODE: ok, compile (C++ error), blueprint, python, hang.
[ -n "$FAKE_LOG" ] && echo "$*" >> "$FAKE_LOG"
case "$*" in
  *-WaitMutex*) [ "$FAKE_MODE" = compile ] && { echo "/work/Source/Lantern/GameBoard.cpp:12:5: error: use of undeclared identifier 'Playr'"; exit 6; }; echo "Result: Succeeded"; exit 0;;
  *CompileAllBlueprints*) [ "$FAKE_MODE" = blueprint ] && { echo "[2026.12.27-10.00.00:000][  0]LogBlueprint: Error: [Compiler] Variable node uses an invalid target"; exit 1; };;
  *Python*|*pythonscript*) echo "[2026.12.27-10.00.00:000][  0]LogPython: map built: /Game/Maps/Main"; [ "$FAKE_MODE" = python ] && { echo "[2026.12.27-10.00.00:000][  0]LogPython: Error: NameError: name 'x' is not defined"; exit 1; };;
  *-game*) [ "$FAKE_MODE" = hang ] && { echo "LogInit: Display: Engine is initialized."; exec sleep 60; };;
esac
echo "LogInit: Display: Success - 0 error(s), 0 warning(s)"
exit 0
