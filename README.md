# Draconis++ in Blood

An experimental rewrite of [Draconis++](https://github.com/xorwyrm/draconisplusplus-monorepo)
in Blood: the library, the command-line program on top of it, the plugins, the C
API and the language bindings. The program takes the same options, reads the same
`config.toml` and prints the same output, apart from the differences below.

| Folder | What's in it |
|---|---|
| `core/src/Lib` | The library, package `drac` |
| `core/src/Host` | Finding, loading and running plugins, package `drac.host` |
| `core/src/CLI` | The program, package `draconis` |
| `core/examples` | An HTTP server and an MCP server that use the library |
| `plugins` | The plugins, one package each |
| `include`, `c-api` | The interface for plugins in shared libraries, and the C API |
| `bindings` | C3, C#, Kotlin, Lua, Python and Rust, on top of the C API |
| `tools`, `nix` | The plugin build helper, and packaging |

See also [writing plugins](docs/plugins.md), [performance](docs/performance.md)
and [reliability](docs/reliability.md).

## Build

You need Blood 0.0.21 or newer, Clang 16 or newer and Python 3. On Windows, also
Visual Studio's C++ tools, and Git Bash for `build.sh`.

```sh
blood pkg fetch
blood build draconis.main -o draconis-blood
blood test
```

`build.sh` also builds the C library, and any plugins you'd rather have as
separate libraries than compiled in. Use it on macOS, where the program has to be
signed to be told what is playing:

```sh
./build.sh --static weather,now_playing --plugins ~/draconis-plugins out
DRAC_PLUGIN_PATH=out/lib/draconis++/plugins out/bin/draconis-blood
```

Without `--static`, every plugin is compiled in except `container_info`, which
asks Docker, Podman and LXD about their containers. Add it with
`--static default,container_info`.

### Windows and Intel Macs

`build.sh` can build for another system. To build for Windows from Linux or macOS
it needs clang, lld and Microsoft's headers and libraries, which
[xwin](https://github.com/Jake-Shadle/xwin) downloads under Microsoft's license:

```sh
xwin --accept-license splat --output ~/xwin
BLOOD_CC=$PWD/tools/windows-clang XWIN=~/xwin ./build.sh --target windows-x64 out
```

On a Mac, `--target macos-x64` builds for Intel Macs.

### Compile the config in

By default the program reads `config.toml` when it runs. `build.sh --config
FILE` compiles one in, and so does `build-fast.sh`. That program ignores
`config.toml` until you build it again. Weather API keys in the config end up in
the program.

### Fastest build

`build-fast.sh` compiles your config in, links statically, and tunes the program
with a profile of itself:

```sh
BLOOD_MUSL_SYSROOT=/path/to/musl ./build-fast.sh ~/.config/draconis++/config.toml out
```

It's for Linux on x86-64, and needs a musl sysroot and `llvm-profdata` from the
same LLVM version as Clang. With that version's `ld.lld` on `PATH` the program
starts a little faster still.

It writes two programs; keep them in the same directory. `draconis-blood` is the
one to run. It leaves out the network code and the SQL engine, and starts
`draconis-blood-full` in its place when it has to fetch the weather, count RPM or
Moss packages again, or compile a config in. A static program can't load plugins
when it runs, so it has only the ones that are compiled in.

### Nix

The flake builds the fastest version for x86-64 Linux, as `draconis-blood` and
also as `draconis++`, so don't install it next to the C++ program. Its Home
Manager module compiles your settings in:

```nix
imports = [inputs.draconisplusplus-blood.homeModules.default];

programs.draconis-blood = {
  enable = true;
  settings = {
    general.name = "Bit";
    packages.enabled = ["nix"];
    plugins.weather = {
      enabled = true;
      provider = "openmeteo";
      units = "imperial";
      coords = { lat = 40.7; lon = -74.0; };
    };
  };
};
```

`settings` takes what `config.toml` does. Without it, the program reads
`config.toml`. Like the C++ module, it has `pluginDirs` and `pluginPackages` for
more plugins, `staticPlugins` to choose among them, and `pluginMode = "dynamic"`
to load plugins when the program runs. A sandboxed build can't profile
everything, so it starts about 0.03 ms slower than one from `build-fast.sh`.

`nix develop` has everything needed to build, test and run `build-fast.sh`.

## What differs from the C++ program

- It runs on Linux, macOS and Windows. Blood can't build for the BSDs, Haiku or
  SerenityOS. See [what was tested](docs/reliability.md#platforms).
- Plugins have [an interface of their own](docs/plugins.md), so it can't load
  plugins built for the C++ program, nor the other way around.
- On Linux, `pci.ids` is read at run time from the usual system paths.
- Its caches live in `draconis++-blood` directories, apart from the C++ ones.
- Package counts are kept until a package database changes, and the GPU, computer
  name and core count until a reboot, rather than for a minute. After plugging in
  an external GPU, run `--clear-cache`.
- JSON and YAML stay valid whatever a value contains, and YAML quotes text that
  looks like a number, such as version `24.10`.
- A weather service's error reply is reported as an error, not as 0 degrees.
- The box is at most 60 columns wide, and longer values wrap. `max_width` in
  `[ui]` changes that, and `max_width = 0` lifts the limit.
- Song titles can't send control codes to the terminal.
- Used memory leaves out the disk cache, which the kernel gives back on demand.
- `--doctor` also covers the CPU and GPU.
- Log lines go to stderr, so they never mix with the output.
- Unknown formats, shells, plugins and logo protocols, malformed numbers and
  failed writes exit with status 1.
- `[plugins.vpn_info] enabled = false` is honoured.
- Distros without their own icon get a generic one, and those without a version
  no longer end in a space.
- Shell completions offer the options that exist, and work in zsh.

Weather requests use Blood's own TLS, which supports TLS 1.3 only and hasn't
been audited. Disable the weather plugin if that matters to you.
