# Writing plugins

A plugin is a folder with a `plugin.json`, a `package.blood` and its sources. It
can be compiled into the program, or built as a shared library that the program
loads when it runs, without changing a line. The plugins in [`plugins`](../plugins)
and yours, anywhere else, are built the same way.

## Create one

Choose a folder for your plugins, then run:

```sh
python3 tools/plugin_helper.py new my_stats --dir ~/draconis-plugins
```

That writes a working info provider to `~/draconis-plugins/my_stats`. Compile it
into the program, with all the others:

```sh
./build.sh --plugins ~/draconis-plugins out
```

Or build it as a library, leaving only the plugins you name compiled in (`none`
for no plugins at all):

```sh
./build.sh --plugins ~/draconis-plugins --static weather out
DRAC_PLUGIN_PATH=out/lib/draconis++/plugins out/bin/draconis-blood --list-plugins
```

You can give `--plugins` more than once. Two plugins can't have the same name.

## The manifest

```jsonc
{
  // Defaults to the folder's name. Also the name of the Blood package.
  "name": "my_stats",
  "description": "Shows my statistics",

  // Or "output_format".
  "type": "info_provider",

  // "all" (the default), or a list of linux, darwin and windows. The plugin is
  // left out elsewhere.
  "platforms": ["all"],

  // Compiled in only when named. For plugins not everyone wants.
  "optional": false,

  // Info providers: has `begin_collect`, see below.
  "early_start": false,

  // Has `settings_source` and `compile_in`, see below.
  "compiled_settings": false
}
```

Sources, C files and dependencies go in the plugin's own `package.blood`, as in
any Blood package.

## The interface

A plugin's namespace has a `metadata` function and a `Plugin` type with a fixed
set of functions: an info provider adds data, such as the weather, and an output
format adds a `--format`. [`plugin.blood`](../core/src/Lib/plugin/plugin.blood)
lists them. They correspond to `IPlugin`, `IInfoProviderPlugin` and
`IOutputFormatPlugin` in the C++ program. If one is missing or has the wrong
signature, the build fails.

Two are optional, and need a line in the manifest:

- `begin_collect` runs before the program reads anything else. Send a request
  there and pick up the answer in `collect_data`. `now_playing` and `vpn_info` do.
- `settings_source` and `compile_in` let `--config` compile a plugin's settings
  in as Blood values, so the program needn't parse them. `weather` does.

### Settings

The program passes the `[plugins.<name>]` table from `config.toml` to
`set_config`, before `initialize`. A plugin may also read its own file from
`config_dir`; by convention, `~/.config/draconis++/plugins/<name>.toml`.

### Slow work

`request_background_refresh` on the context starts `--refresh-plugin <name>` in a
process of its own and returns true, so a plugin can show what it has now and
have something newer next time. In that process `refreshing` is true: fetch,
rather than reading the cache. Programs that use the library don't offer this,
and it returns false there.

## Where libraries are looked for

1. The folders in `DRAC_PLUGIN_PATH`, separated by colons, or semicolons on Windows.
2. `/usr/local/lib/draconis++/plugins`, `/usr/lib/draconis++/plugins`,
   `~/.local/lib/draconis++/plugins` and `./plugins`.
   On Windows: `draconis++\plugins` in `%LOCALAPPDATA%` and `%APPDATA%`,
   `%USERPROFILE%\.config\draconis++\plugins` and `.\plugins`.

A plugin that's compiled in wins over a library with its name. The static program
from `build-fast.sh` can't load libraries, and doesn't look for them.

## Libraries in other languages

The program talks to a plugin library through the C functions in
[`draconis_plugin.h`](../include/draconis_plugin.h), so a plugin can be written
in anything that can export them. For a Blood plugin, `tools/plugin_helper.py
module` generates them.

The C++ program's plugins export C++ classes instead. Both sides check the other's
version number first, and refuse with "Plugin ABI mismatch".

## Nix

`pluginDirs` takes folders with plugins, and `pluginPackages` packages laid out
the same way. Plugins can use the libraries that come with Blood; the sandboxed
build can't download others.
