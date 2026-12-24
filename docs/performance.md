# Performance

What keeps a run short, and what to watch when changing the code. To compare two
builds, alternate their runs: the machine's own noise is larger than most changes.

## Only what's asked for

A `--compact` template and a custom layout read just the fields they show. The
automatic layout, `--doctor` and `--format` read everything. The same goes for
plugins: only those whose provider id is asked for are initialized, so
`Plugin.create` and `provider_id` should be cheap, and the id shouldn't change.
A plugin in a library has to be opened to learn its id; one that's compiled in
doesn't.

`now_playing` sends its question before the program reads anything else, and picks
up the answer at the end.

## The cache

Values that need work are kept with a mark of what they depend on, and hold for as
long as the mark does: package counts with the size and time of the package
database, and the computer's name, GPU and core count with the boot. The program
keeps them in one file, `facts`, which it reads once. Memory, disk use, uptime and
the like are always read.

The library's functions in `drac.system` keep values for a minute, like the C++
ones, so programs that ask repeatedly should hold on to their `Cache`, or to the
cache manager of the C API.

## The weather

A reading counts as fresh for 30 minutes. After that the program shows the last
one, for up to 6 hours, and starts `--refresh-plugin weather` in the background.
Any plugin can do the same with `request_background_refresh`.

## The fastest build

`build-fast.sh` adds, roughly in order of what they save:

- A static program: no dynamic linking.
- Two programs. The one you run has no network code and no SQL engine, and starts
  the other in its place in the rare runs that need them (`split.blood`).
- Settings compiled in, so there is no file to find and parse.
- A profile of the program itself, which puts the code that runs together and
  the rest out of the way.
- Two small C files in `core/src/CLI/c` that spare Blood's runtime some work at
  startup.
