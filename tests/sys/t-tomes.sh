#!/bin/sh
. tests/sys/env.sh

cp tomes/*.tome "$HOME/.local/share/tundra/tome/"
chmod 644 "$HOME/.local/share/tundra/tome/"*.tome
check "$(./tome tome 2>"$tmp/err" | head -1)" "tome - the manual of Tundra" \
	"the tome of tome"
check "$(cat "$tmp/err")" "" "the tomes of tome have no errors"
check "$("$tmp/bin/man" man | head -1)" "man - the manual pages, read by tome" \
	"the tome of man"
check "$("$tmp/bin/whatis" apropos whatis)" "apropos (tome)       - list the pages whose name or brief have these words
whatis (tome)        - the line of each named page" "the tomes of apropos and whatis"
check "$(./tome tome | grep -c -- '^  --line -- ')" 1 "the modes are in the text"

exit $fail
