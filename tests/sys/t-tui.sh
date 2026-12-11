#!/bin/sh
. tests/sys/env.sh
TOME_TMP="$tmp" python3 -I tests/sys/tui.py || fail=1
exit $fail
