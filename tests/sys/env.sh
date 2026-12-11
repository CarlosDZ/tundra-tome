tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/home/.local/share/tundra/tome" "$tmp/bin"
cp tests/sys/data/tomes/*.tome "$tmp/home/.local/share/tundra/tome/"
chmod 644 "$tmp/home/.local/share/tundra/tome/"*.tome
cp -R tests/sys/data/man "$tmp/man"
for p in man apropos whatis; do
	ln -s "$PWD/tome" "$tmp/bin/$p"
done
export HOME="$tmp/home" MANPATH="$tmp/man"
unset XDG_CACHE_HOME HERMIT_LINE
fail=0

check() {
	if [ "$1" = "$2" ]; then
		echo "ok - $3"
	else
		echo "not ok - $3 (got '$1', want '$2')"
		fail=1
	fi
}
