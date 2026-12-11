#!/bin/sh
. tests/sys/env.sh

check "$(./tome ls | head -1)" "ls(1) - list directory contents" \
	"a page without a terminal is text"
check "$(./tome ls | grep -c -- '-l -- use a long listing format')" 1 \
	"the text lists the flags"
check "$("$tmp/bin/man" ls | head -1)" "ls(1) - list directory contents" \
	"man is tome"
check "$("$tmp/bin/man" 1 du | head -1)" "du(1) - estimate file space usage" \
	"man takes a section"
check "$("$tmp/bin/man" -k disk | grep -c '^du (1) *- estimate file space usage$')" 1 \
	"man -k disk lists du"
check "$("$tmp/bin/apropos" disk | grep -c '^du (1)')" 1 "apropos is man -k"
check "$("$tmp/bin/whatis" ls)" "ls (1)               - list directory contents" \
	"whatis gives the line of a name"
"$tmp/bin/whatis" nosuch >/dev/null 2>&1
check $? 1 "whatis of an unknown name exits 1"
"$tmp/bin/apropos" zzzzzz >/dev/null 2>&1
check $? 1 "apropos without results exits 1"
./tome nosuch >/dev/null 2>&1
check $? 1 "an unknown page exits 1"
check "$(./tome | grep -c '^  greet - say a word$')" 1 \
	"the library lists the tomes as text"
check "$(./tome greet | head -1)" "greet - say a word" "a tome as text"
check "$(./tome --line 'ls -l' | head -1)" "ls(1) - list directory contents" \
	"--line without a terminal is the page as text"
./tome --line 'nosuch -x' >/dev/null 2>&1
check $? 1 "--line of an unknown command exits 1"

test -s "$HOME/.cache/tundra/tome/man"
check $? 0 "the index is kept in the cache"
cat > "$tmp/man/man1/df.1" <<'EOP'
.TH DF 1
.SH NAME
df \- report file system space usage
EOP
check "$("$tmp/bin/whatis" df)" "df (1)               - report file system space usage" \
	"a new page enters the index"

sed 's/^name = greet/name = evil/' tests/sys/data/tomes/greet.tome \
	>"$tmp/home/.local/share/tundra/tome/evil.tome"
chmod 664 "$tmp/home/.local/share/tundra/tome/evil.tome"
./tome evil >/dev/null 2>&1
check $? 1 "a tome writable by others is not read"
check "$(./tome | grep -c evil)" 0 "nor listed"
exit $fail
