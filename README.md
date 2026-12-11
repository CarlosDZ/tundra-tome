# tundra-tome

Manual of Tundra OS: a terminal interface that reads tomes, its own pages, and
troff pages when a program has no tome. `man` is the same program. Its design
is in ADR-055 of [Tundra-OS](https://github.com/CarlosDZ/Tundra-OS).

## Usage

```
tome [name [subcommand...]]
tome file
tome --version
```

Without a name, tome opens the library.

## Exit status

`0` on success, `1` when it cannot open what was asked, `2` on invalid usage.

## Tests

`make check-unit` builds and runs the unit tests with ASan and UBSan.
`make check` adds the tests of the built program. With `TOME_DEV`, both build
against a tundra-libtome tree instead of the installed library.
