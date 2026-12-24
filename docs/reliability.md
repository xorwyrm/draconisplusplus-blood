# Reliability

## Plugins in libraries

A plugin library answers `DracPluginAbiVersion` with 4, and is refused before
anything else is called if it doesn't. The interface is plain C, so a plugin
doesn't have to be built with the same compiler as the program.

- A library that can't be opened, is refused or fails to start is left out; the
  rest of the program carries on. `--list-plugins` and `-l debug` say why.
- Texts are copied into the program's memory, and never referred to later.
- A plugin library brings its own copy of `drac`, opens the cache itself and
  writes its own log lines, at the level the program was started with.
- On macOS and Windows a library stays loaded until the program ends, because the
  system may still call into it.

A plugin runs inside the program, as it does in the C++ version: one that crashes
takes the program with it. Only install plugins you trust.

## The C API

- Every handle from `DracLoadPlugin` or `DracLoadPluginFromPath` is an instance of
  its own, compiled in or not. Configure it before initializing it.
- What a function allocates is freed by the matching `DracFree…` function, and
  only once.
- Calls may come from several threads; they take turns. Don't destroy a handle
  while another thread uses it.
- Failures come back as error codes, null or an empty list.

## The cache

Files are written under another name and then renamed, so a reader never sees half
of one. An unreadable or damaged file counts as empty. Keys can't point outside the
cache directory, and settings such as API keys aren't written to it.

## Platforms

| Platform | State |
|---|---|
| Linux, x86-64 | Tested |
| Linux, ARM | Should work; not tested |
| macOS, Apple silicon | Tested |
| macOS, Intel | Tested without a playing track or a battery |
| Windows, x64 | Tested on Windows Server 2022 and 2025 for every change, but not with a battery, several displays or WSL containers; a playing track and a VPN only on compatible systems |
| Windows, ARM | Not tested |
| BSD, Haiku, SerenityOS | Not possible: Blood doesn't build for them |

A readout that isn't available is an error, never a zero. `build-fast.sh` is for
Linux on x86-64.

## Tests

`blood test` runs them all: ports of the C++ tests, and more for the parsers and
the cache. They need no network and write only to temporary directories. The C
API's are C programs in `c-api/tests`, and most bindings have an example or test of
their own.
