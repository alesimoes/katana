#!/bin/sh
# Stand-in for the engine in tools/tooltest/game.sh: it logs its arguments in $FAKE_LOG and prints what the real 4.7.2 prints.
# FAKE_MODE: ok, parse, runtime, noise, exit (the tests script fails), hang, crash.
[ -n "$FAKE_LOG" ] && echo "$*" >> "$FAKE_LOG"
case "$*" in *--version*) echo "4.7.2.stable.fake"; exit 0;; esac
echo "Godot Engine v4.7.2.stable.fake - https://godotengine.org"
case "$*" in
  *--import*) exit 0;;
  *load_all.tscn*) [ "$FAKE_MODE" = parse ] && printf 'SCRIPT ERROR: Parse Error: Expected parameter name.\n          at: GDScript::reload (res://scripts/x.gd:2)\nERROR: Failed to load script "res://scripts/x.gd" with error "Parse error".\n   at: load (modules/gdscript/gdscript.cpp:3041)\n'
    echo "loaded 3 scripts and scenes"; exit 0;;
  *run_tests.gd*) [ "$FAKE_MODE" = exit ] && { echo "FAIL a rule"; exit 1; }; echo "0 failed"; exit 0;;
esac
case "$FAKE_MODE" in
  runtime) printf "\033[1;31mSCRIPT ERROR:\033[0m Cannot call method 'x' on a null value.\n          at: _draw (res://scripts/main.gd:12)\n";;
  noise) printf 'ERROR: 2 resources still in use at exit (run with --verbose for details).\n   at: clear (core/io/resource.cpp:810)\n';;
  hang) sleep 60;;
  crash) kill -SEGV $$;;
esac
exit 0
