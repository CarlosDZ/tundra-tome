# tundra-tome

Manual of Tundra OS: a terminal interface that reads tomes, its own pages, and
troff pages when a program has no tome. `man`, `apropos` and `whatis` are the
same program. Its design is in ADR-055 of
[Tundra-OS](https://github.com/CarlosDZ/Tundra-OS).

## Usage

```
tome [name [subcommand...]]
tome file
tome --line command
tome --version
man [section] name [subcommand...]
man -k word...
man -f name...
apropos word...
whatis name...
```

Without a name, tome opens the library. When its output is not a terminal,
tome writes the page as text. `man 5 name` opens the tome of a file called
`name` when there is one. `tome --line` opens the tome of a command line with
the line loaded in the builder: its flags marked and its values in their
holes; what the tome does not know stays at the end as written.

The package links `man`, `apropos` and `whatis` to `tome` through the `man`
group of xbps-alternatives, and installs their tomes and the tome of `tome`
from `tomes/`.

## Keys

| Key | Does |
|-----|------|
| `j` `k`, arrows | Move; a count before them moves that many |
| `l` | Unfold, or open the tome, subcommand or mode; Enter too in the library and in Related |
| `h` | Fold, or go up a level |
| Tab | Switch between the list and Related |
| `f` | Put a letter on each visible link; typing it follows the link |
| Ctrl+O | Go back |
| `/` | Search: the library, or the book of the tome |
| Space | Mark a flag or key and write in its hole |
| `i` | Write in a hole |
| `X` | Drop what was built |
| Enter | On a cover, leave the command for hermit, or copy the block of a file; an empty hole goes as `<name>` |
| Shift+Enter, `!` | Run the command, after asking |
| `q`, Ctrl+C | Quit |

Inside a hole: Tab and Shift+Tab move between holes, Ctrl+J and Ctrl+K choose
a value, Esc goes back to the list. The click works on lines, links, holes,
values and results.

## Files

| Path | What |
|------|------|
| `/usr/share/tundra/tome/*.tome` | Tomes of the system |
| `~/.local/share/tundra/tome/*.tome` | Tomes of the user; they win over the system's |
| `~/.cache/tundra/tome/man` | Index of the troff pages in `MANPATH` |

A tome runs commands, so it is read only if it belongs to the user or to root
and nobody else can write it or its folder. Its commands run with a time limit
of two seconds.

## Environment

| Variable | Use |
|----------|-----|
| `MANPATH` | Folders of troff pages; by default `/usr/local/share/man:/usr/share/man` |
| `HERMIT_LINE` | File where Enter leaves the command; without it, tome prints the command and copies it with OSC 52 |
| `TERM` | `linux` draws symbols in ASCII |

## Exit status

`0` on success, `1` when it cannot open what was asked or finds nothing, `2`
on invalid usage.

## Tests

`make check-unit` builds and runs the unit tests with ASan and UBSan.
`make check` adds the tests of the built program, which drive it in a pty
with Python 3. With `TOME_DEV`, both build against a tundra-libtome tree
instead of the installed library.
