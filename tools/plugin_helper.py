#!/usr/bin/env python3
"""Plugin build helper for Draconis++ in Blood.

The single source of truth for plugin manifests (plugin.json). `configure` uses it to set up a build, and
it also scaffolds new plugins and generates the run-time plugin packages.

Subcommands:
  discover <dir>...                List discovered plugins as "name|path" lines.
                                   A plugin is any direct subdirectory of <dir>
                                   that contains a plugin.json manifest.
  info <plugin_dir> --platform X   Print machine-readable build info for one
                                   plugin, filtered for the given host platform.
  registry [<plugin_dir>...]       Generate the StaticPlugins source that
                                   compiles these plugins in.
  module <plugin_dir> <out_dir>    Write a Blood package (package.blood and
                                   module.blood) whose @export functions
                                   implement the run-time plugin ABI in
                                   include/draconis_plugin.h for this plugin's
                                   Plugin type. Build it with
                                   `blood build <out_dir> --emit cdylib -o <name>.so`
                                   (.dylib on macOS, .dll on Windows).
  configure <tree> [--static default|all|none|NAME,...] [--plugins DIR]... [--libraries DIR] [--platform X]
                                   Set up a copy of the source tree for a build
                                   (build.sh and build-fast.sh do this): copy
                                   the plugins found in each DIR into it,
                                   compile the --static ones in (by default all
                                   that aren't optional), and write a
                                   module package to <tree>/modules for each of
                                   the others. With Blood's source in --libraries,
                                   take the libraries that come with it from there,
                                   so that nothing has to be downloaded. Plugins
                                   that don't support --platform are left out: this
                                   system, unless it says otherwise.
  new <name> --dir DIR             Scaffold a new info provider plugin.

A generated module package depends on `drac` and on the plugin package (by path),
so build it in a workspace that contains `drac` and lists OUT_DIR as a member.

plugin.json schema:
  {
    "name": "my_plugin",              // defaults to the directory name; also the Blood package
    "description": "...",
    "type": "info_provider",          // or "output_format"
    "platforms": ["linux", "darwin"], // or "all" (default); "platform" (string) also accepted
    "optional": false,                // compiled in only when named
    "early_start": false,             // info providers: has begin_collect
    "compiled_settings": false        // has settings_source and compile_in
  }

Sources and dependencies are the plugin's own package.blood. Platform names: linux, darwin, windows.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import sys
from pathlib import Path


def fail(message: str) -> None:
    print(f"plugin_helper: error: {message}", file=sys.stderr)
    sys.exit(1)


def load_manifest(plugin_dir: Path) -> dict:
    manifest_path = plugin_dir / "plugin.json"
    if not manifest_path.is_file():
        fail(f"no plugin.json found in {plugin_dir}")
    try:
        data = json.loads(manifest_path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        fail(f"{manifest_path}: invalid JSON: {exc}")
    if not isinstance(data, dict):
        fail(f"{manifest_path}: manifest must be a JSON object")
    kind = data.get("type")
    if kind not in ("info_provider", "output_format"):
        fail(f'{manifest_path}: "type" must be "info_provider" or "output_format"')
    return data


def manifest_name(plugin_dir: Path, data: dict) -> str:
    name = data.get("name", plugin_dir.name)
    if not valid_name(name):
        fail(f'invalid plugin name "{name}" (use lowercase letters, digits, underscores)')
    return name


def valid_name(name: str) -> bool:
    return bool(name) and name.replace("_", "").isalnum() and name == name.lower() and not name[0].isdigit()


def platform_matches(platforms, host: str) -> bool:
    """platforms may be missing/None, "all", a platform string, or a list."""
    if not platforms:
        return True
    if isinstance(platforms, str):
        platforms = [platforms]
    return "all" in platforms or host in platforms


def discover(dirs) -> dict[str, Path]:
    seen: dict[str, Path] = {}
    for search_dir in dirs:
        base = Path(search_dir)
        if not base.is_dir():
            continue
        for sub in sorted(base.iterdir()):
            if not (sub / "plugin.json").is_file():
                continue
            name = manifest_name(sub, load_manifest(sub))
            if name in seen:
                fail(f'duplicate plugin name "{name}": found in both {seen[name]} and {sub}')
            seen[name] = sub.resolve()
    return seen


def cmd_discover(args: argparse.Namespace) -> None:
    for name, path in discover(args.dirs).items():
        print(f"{name}|{path}")


def cmd_info(args: argparse.Namespace) -> None:
    plugin_dir = Path(args.plugin_dir)
    data = load_manifest(plugin_dir)
    supported = platform_matches(data.get("platforms", data.get("platform")), args.platform)
    print(f"NAME|{manifest_name(plugin_dir, data)}")
    print(f"TYPE|{data['type']}")
    print(f"SUPPORTED|{'yes' if supported else 'no'}")


def registry(plugin_dirs) -> str:
    """The Blood source that holds one of each plugin and calls it by name."""
    plugins = sorted((manifest_name(d, load_manifest(d)), load_manifest(d)) for d in map(Path, plugin_dirs))
    names = [name for name, _ in plugins]
    providers = [name for name, data in plugins if data["type"] == "info_provider"]
    formats = [name for name, data in plugins if data["type"] == "output_format"]
    early = [name for name, data in plugins if data.get("early_start")]
    settings = [name for name, data in plugins if data.get("compiled_settings")]
    out: list[str] = []

    def fn(signature: str, among: list[str], call: str, otherwise: str, value: bool = True) -> None:
        out.append(f"\npub fn {signature} {{")
        for name in among:
            body = call.replace("@", name)
            out.append(f'    if name == "{name}" {{ {"return " + body if value else body + "; return"} }}' if value else
                       f'    if name == "{name}" {{\n        {body}\n        return\n    }}')
        if otherwise:
            out.append(f"    {otherwise}")
        out.append("}")

    unknown = 'fail drac.Error.new(.NotFound, "Plugin \'$name\' not found")'
    rt = "needs { drac.Rt }"
    out += [
        "// Generated by tools/plugin_helper.py registry; do not edit.",
        "",
        "/// The plugins compiled in: one of each, called by name.",
        "namespace drac.host",
        "",
        f"pub const STATIC_PLUGINS: [str; {len(names)}] = [{', '.join(chr(34) + n + chr(34) for n in names)}]",
        "",
        "pub struct StaticPlugins {",
        *(f"    pub {name}: {name}.Plugin" for name in names),
        "}",
        "",
        "pub fn StaticPlugins.create() -> StaticPlugins {",
        f"    StaticPlugins {{ {', '.join(f'{n}: {n}.Plugin.create()' for n in names)} }}",
        "}",
    ]
    s = "mut s: StaticPlugins, name: str"
    fn("is_static(name: str) -> bool", names, "true", "false")
    fn("static_metadata(name: str) -> Option<drac.PluginMeta>", names, ".Some(@.metadata())", ".None")
    fn("settings_source(name: str, toml: str) -> Option<str> needs { std.Log }", settings, "@.settings_source(toml)", ".None")
    fn(f"StaticPlugins.set_config({s}, toml: str) {rt} fails {{ drac.Error }}", names, "s.@.set_config(toml)?", unknown, False)
    fn(f"StaticPlugins.initialize({s}, ctx: drac.plugin.Context, mut cache: drac.cache.Cache) {rt} fails {{ drac.Error }}", names, "s.@.initialize(ctx, mut cache)?", unknown, False)
    fn(f"StaticPlugins.shutdown({s}) {rt}", names, "s.@.shutdown()", "", False)
    fn("StaticPlugins.is_ready(s: StaticPlugins, name: str) -> bool", names, "s.@.is_ready()", "false")
    fn("StaticPlugins.provider_id(s: StaticPlugins, name: str) -> str", providers, "s.@.provider_id()", '""')
    fn(f"StaticPlugins.begin_collect({s}) {rt}", early, "s.@.begin_collect()", "", False)
    fn(f"StaticPlugins.collect_data({s}, mut cache: drac.cache.Cache) {rt} fails {{ drac.Error }}", providers, "s.@.collect_data(mut cache)?", unknown, False)
    fn("StaticPlugins.fields(s: StaticPlugins, name: str) -> Vec<drac.FieldEntry>", providers, "s.@.fields()", "[]")
    fn("StaticPlugins.display_value(s: StaticPlugins, name: str) -> str fails { drac.Error }", providers, "s.@.display_value()?", unknown)
    fn("StaticPlugins.display_icon(s: StaticPlugins, name: str) -> str", providers, "s.@.display_icon()", '""')
    fn("StaticPlugins.display_label(s: StaticPlugins, name: str) -> str", providers, "s.@.display_label()", '""')
    fn("StaticPlugins.last_error(s: StaticPlugins, name: str) -> Option<str>", providers, "s.@.last_error()", ".None")
    fn("StaticPlugins.is_enabled(s: StaticPlugins, name: str) -> bool", providers, "s.@.is_enabled()", "false")
    fn("StaticPlugins.format_names(s: StaticPlugins, name: str) -> Vec<str>", formats, "s.@.format_names()", "[]")
    fn("StaticPlugins.format_output(s: StaticPlugins, name: str, format: str, data: Vec<drac.Pair>, readings: Vec<drac.Reading>) -> str fails { drac.Error }", formats, "s.@.format_output(format, data, readings)?", unknown)
    fn("StaticPlugins.file_extension(s: StaticPlugins, name: str, format: str) -> str", formats, "s.@.file_extension(format)", '""')
    return "\n".join(out) + "\n"


def cmd_registry(args: argparse.Namespace) -> None:
    print(registry(args.plugin_dirs), end="")


def host_platform() -> str:
    return {"win32": "windows"}.get(sys.platform, sys.platform)


def add_members(tree: Path, members) -> None:
    workspace = tree / "workspace.blood"
    lines = "".join(f'\n        "{member}",' for member in members)
    text = workspace.read_text(encoding="utf-8")
    workspace.write_text(text.replace("members: [", "members: [" + lines, 1), encoding="utf-8")


def copy_files(source: Path, target: Path) -> None:
    """Copies a folder's files, but not read-only permissions, nor packages inside it."""
    target.mkdir(parents=True, exist_ok=True)
    for entry in source.iterdir():
        if entry.is_file():
            shutil.copyfile(entry, target / entry.name)
        elif not (entry / "package.blood").is_file():
            copy_files(entry, target / entry.name)


def dependencies(package: str) -> list[str]:
    """The names in the `deps` list of a package.blood."""
    start = re.search(r"^ *deps: \[", package, re.MULTILINE)
    if not start:
        return []
    depth, end = 1, start.end()
    while depth:
        depth += {"[": 1, "]": -1}.get(package[end], 0)
        end += 1
    return re.findall(r'name: "([^"]+)"', package[start.end() : end])


def copy_libraries(tree: Path, source: Path) -> None:
    """Makes the `source: .Blood` dependencies, and what those need, members of the workspace."""
    wanted: list[str] = []
    for package in tree.rglob("package.blood"):
        text = package.read_text(encoding="utf-8")
        wanted += re.findall(r'name: "([^"]+)", source: \.Blood', text)
        package.write_text(text.replace(", source: .Blood", ""), encoding="utf-8")
    members: list[str] = []
    while wanted:
        member = "pkg/" + wanted.pop().replace(".", "/")
        if member not in members:
            members.append(member)
            copy_files(source / member, tree / member)
            wanted += dependencies((tree / member / "package.blood").read_text(encoding="utf-8"))
    add_members(tree, members)


def configure(tree: Path, static: str, roots, libraries: str | None, platform: str) -> None:
    for name, path in discover(roots).items():
        target = tree / "plugins" / name
        if target.exists():
            fail(f'duplicate plugin name "{name}": found in both {target} and {path}')
        copy_files(path, target)
    plugins = {}
    for name, path in discover([tree / "plugins"]).items():
        data = load_manifest(path)
        if platform_matches(data.get("platforms", data.get("platform")), platform):
            plugins[name] = path
        else:
            shutil.rmtree(path)
    sets = {"none": [], "all": list(plugins), "default": [n for n, d in plugins.items() if not load_manifest(d).get("optional")]}
    wanted = sorted({name for part in static.split(",") if part for name in sets.get(part, [part])})
    for name in wanted:
        if name not in plugins:
            fail(f'unknown static plugin "{name}" (found: {", ".join(plugins)})')

    host = tree / "core/src/Host"
    (host / "static_plugins.blood").write_text(registry(plugins[n] for n in wanted), encoding="utf-8")
    lines = (host / "package.blood").read_text(encoding="utf-8").splitlines(keepends=True)
    first = next(i for i, line in enumerate(lines) if 'Dep { name: "drac"' in line)
    last = next(i for i, line in enumerate(lines) if i > first and line.strip() == "]")
    deps = [f'        Dep {{ name: "{n}", allow_ffi: true, caps: [{PLUGIN_CAPS}] }}\n' for n in wanted]
    (host / "package.blood").write_text("".join(lines[: first + 1] + deps + lines[last:]), encoding="utf-8")

    others = [n for n in plugins if n not in wanted]
    for name in others:
        module(plugins[name], tree / "modules" / name)
    if others:
        add_members(tree, ["modules/*"])
    if libraries:
        copy_libraries(tree, Path(libraries))


def cmd_configure(args: argparse.Namespace) -> None:
    configure(Path(args.tree), args.static, args.plugins, args.libraries, args.platform)


PLUGIN_CAPS = ".Clock, .Env, .Fs, .Net, .Process, .Random, .Scheduler, .Stdio"

MODULE_SYMBOLS = [
    "DracPluginAbiVersion",
    "CreatePlugin",
    "DestroyPlugin",
    "DracPluginMetadata",
    "DracPluginSetConfig",
    "DracPluginIsEnabled",
    "DracPluginStart",
    "DracPluginError",
    "DracPluginShutdown",
    "DracPluginCollect",
    "DracPluginReading",
    "DracPluginFormat",
    "DracPluginFormatted",
]

MODULE_PACKAGE_TEMPLATE = """/// Run-time plugin package for @NAME@, generated by tools/plugin_helper.py.
Package {
    name: "@PKG@"
    version: "0.1.0"
    src: "."
    deps: [
        Dep { name: "drac", allow_ffi: true, caps: [@CAPS@] }
        Dep { name: "@NAME@", source: .Path { path: "@PLUGIN@" }, allow_ffi: true, caps: [@CAPS@] }
    ]
    ffi: Ffi {
        symbols: [@SYMBOLS@]
    }
}
"""

MODULE_HEADER = """/// Run-time plugin entry points for `@NAME@`, generated by tools/plugin_helper.py.
///
/// The plugin instance lives in the `std.hot` box whose handle `CreatePlugin` returns, so it
/// outlives each call and is dropped by `DestroyPlugin`. Entry points that need the host's
/// services take the state out of its box with `try_box_take`, run their helper, and put it
/// back with `try_box_put`; result texts stay in the state until the next call replaces them,
/// so the host can ask again with a larger buffer.
namespace @PKG@

priv struct State {
    plugin: @NAME@.Plugin,
    cache: drac.cache.Cache,
    metadata: str,
    error: str,
    reading: str,
    formatted: str,
    started: bool,
    level: std.log.Level,
}
"""

MODULE_MAKE_STATE_INFO = """
priv fn make_state() -> State needs { std.sys.Env } {
    let p = @NAME@.Plugin.create()
    let meta = drac.plugin.sdk.encode_metadata(@NAME@.metadata(), @NAME@.Plugin.provider_id(p), [])
    State { plugin: p, cache: drac.cache.Cache.open(false), metadata: meta, error: "", reading: "", formatted: "", started: false, level: .Info }
}
"""

MODULE_MAKE_STATE_FORMAT = """
priv fn make_state() -> State needs { std.sys.Env } {
    let p = @NAME@.Plugin.create()
    let meta = drac.plugin.sdk.encode_metadata(@NAME@.metadata(), "", @NAME@.Plugin.format_names(p))
    State { plugin: p, cache: drac.cache.Cache.open(false), metadata: meta, error: "", reading: "", formatted: "", started: false, level: .Info }
}
"""

MODULE_START_STATE = """
priv fn set_config_state(mut st: State, settings: [u8]) -> i32 needs { drac.Rt } {
    let settings_text = try {
        std.text.from_utf8_slice(settings)?
    } catch {
        std.Malformed { .. } => {
            st.error = "Plugin settings are not UTF-8"
            return drac.Code.index(.InvalidArgument).to_i32() + 1
        },
    }
    match try { st.plugin.set_config(settings_text)? } {
        .Ok(_) => {
            st.error = ""
            0
        },
        .Err(e) => {
            st.error = e.message.clone()
            drac.Code.index(e.code).to_i32() + 1
        },
    }
}

priv fn start_state(mut st: State, ctx: drac.plugin.Context, ignore_cache: bool) -> i32 needs { drac.Rt } {
    st.cache = drac.cache.Cache.open(ignore_cache)
    match try { st.plugin.initialize(ctx, mut st.cache)? } {
        .Ok(_) => {},
        .Err(e) => {
            st.error = e.message.clone()
            return drac.Code.index(e.code).to_i32() + 1
        },
    }
    st.started = true
    if !st.plugin.is_ready() {
        st.error = "Plugin initialized but is not ready"
        return drac.Code.index(.ApiUnavailable).to_i32() + 1
    }
    st.error = ""
    0
}

priv fn shutdown_state(mut st: State) needs { drac.Rt } {
    if st.started {
        st.plugin.shutdown()
        st.started = false
    }
}
"""

MODULE_COLLECT_STATE = """
priv fn collect_state(mut st: State) -> i32 needs { drac.Rt } {
    if !st.plugin.is_enabled() {
        st.reading = ""
        return -1
    }
    let reading = drac.Reading {
        id: st.plugin.provider_id(),
        icon: st.plugin.display_icon(),
        label: st.plugin.display_label(),
        fields: .None,
        value: .None,
        error: .None,
    }
    let status: i32 = 0
    match try { st.plugin.collect_data(mut st.cache)? } {
        .Ok(_) => {
            reading.fields = .Some(st.plugin.fields())
            match try { st.plugin.display_value()? } {
                .Ok(text) => {
                    reading.value = .Some(text)
                },
                .Err(e) => {
                    reading.error = .Some(e.message.clone())
                    st.error = e.message.clone()
                },
            }
        },
        .Err(e) => {
            reading.error = .Some(e.message.clone())
            st.error = e.message.clone()
            status = drac.Code.index(e.code).to_i32() + 1
        },
    }
    if st.plugin.last_error() is .Some(message) {
        reading.error = .Some(message.clone())
        st.error = message.clone()
    }
    st.reading = drac.plugin.sdk.encode_reading(reading)
    status
}
"""

MODULE_FORMAT_STATE = """
priv fn format_state(mut st: State, request: [u8]) -> i32 needs { drac.Rt } {
    let text = try {
        std.text.from_utf8_slice(request)?
    } catch {
        std.Malformed { .. } => {
            st.error = "Plugin format request is not UTF-8"
            return drac.Code.index(.InvalidArgument).to_i32() + 1
        },
    }
    let req = match try { drac.plugin.sdk.decode_format_request(text)? } {
        .Ok(req) => req,
        .Err(e) => {
            st.error = e.message.clone()
            return drac.Code.index(e.code).to_i32() + 1
        },
    }
    match try { st.plugin.format_output(req.format, req.data, req.readings)? } {
        .Ok(out) => {
            st.formatted = out
            st.error = ""
            0
        },
        .Err(e) => {
            st.error = e.message.clone()
            drac.Code.index(e.code).to_i32() + 1
        },
    }
}
"""

MODULE_EXPORTS_COMMON = """
@export("DracPluginAbiVersion")
pub fn abi_version() -> u32 { 4u32 }

@export("CreatePlugin")
pub fn create_plugin() -> std.ffi.MutPtr<u8> {
    provide { std.sys.Host, std.os.Libc, drac.libc.Sys, drac.log.Terminal(.Info), std.Unsafe } {
        let st = make_state()
        match std.hot.try_box_new<State>(move st) {
            .Ok(handle) => std.ffi.MutPtr.from_raw(handle),
            .Err(_) => std.ffi.MutPtr.null(),
        }
    }
}

@export("DestroyPlugin")
pub fn destroy_plugin(plugin: std.ffi.MutPtr<u8>) {
    let _ = std.hot.try_box_drop<State>(plugin.raw())
}

@export("DracPluginMetadata")
pub fn plugin_metadata(plugin: std.ffi.MutPtr<u8>, mut out: [u8]) -> i64 {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return 0 }
    let n = drac.plugin.sdk.copy_out(st.metadata, mut out)
    let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
    n
}

@export("DracPluginSetConfig")
pub fn plugin_set_config(plugin: std.ffi.MutPtr<u8>, toml: [u8]) -> i32 {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return drac.Code.index(.InternalError).to_i32() + 1 }
    provide { std.sys.Host, std.os.Libc, drac.libc.Sys, drac.log.Terminal(st.level) } {
        let status = set_config_state(mut st, toml)
        let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
        status
    }
}

@export("DracPluginStart")
pub fn plugin_start(plugin: std.ffi.MutPtr<u8>, context_json: [u8], ignore_cache: bool) -> i32 {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return drac.Code.index(.InternalError).to_i32() + 1 }
    let status: i32 = drac.Code.index(.InternalError).to_i32() + 1
    let context: Option<drac.plugin.Context> = try {
        .Some(std.json.decode<drac.plugin.Context>(std.text.from_utf8_slice(context_json)?)?)
    } catch {
        _ => .None
    }
    if context is .Some(ctx) {
        st.level = ctx.level()
        provide { std.sys.Host, std.os.Libc, drac.libc.Sys, drac.log.Terminal(st.level) } {
            status = start_state(mut st, ctx, ignore_cache)
        }
    } else {
        st.error = "Invalid plugin context JSON"
    }
    let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
    status
}

@export("DracPluginError")
pub fn plugin_error(plugin: std.ffi.MutPtr<u8>, mut out: [u8]) -> i64 {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return 0 }
    let n = drac.plugin.sdk.copy_out(st.error, mut out)
    let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
    n
}

@export("DracPluginShutdown")
pub fn plugin_shutdown(plugin: std.ffi.MutPtr<u8>) {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return }
    provide { std.sys.Host, std.os.Libc, drac.libc.Sys, drac.log.Terminal(st.level) } {
        shutdown_state(mut st)
        let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
    }
}
"""

MODULE_EXPORTS_INFO = """
@export("DracPluginIsEnabled")
pub fn plugin_is_enabled(plugin: std.ffi.MutPtr<u8>) -> i32 {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return 0 }
    let enabled = st.plugin.is_enabled()
    let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
    if enabled { 1 } else { 0 }
}

@export("DracPluginCollect")
pub fn plugin_collect(plugin: std.ffi.MutPtr<u8>) -> i32 {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return drac.Code.index(.InternalError).to_i32() + 1 }
    provide { std.sys.Host, std.os.Libc, drac.libc.Sys, drac.log.Terminal(st.level) } {
        let status = collect_state(mut st)
        let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
        status
    }
}

@export("DracPluginReading")
pub fn plugin_reading(plugin: std.ffi.MutPtr<u8>, mut out: [u8]) -> i64 {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return 0 }
    let n = drac.plugin.sdk.copy_out(st.reading, mut out)
    let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
    n
}

@export("DracPluginFormat")
pub fn plugin_format(plugin: std.ffi.MutPtr<u8>, request: [u8]) -> i32 {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return drac.Code.index(.InternalError).to_i32() + 1 }
    provide { std.sys.Host, std.os.Libc, drac.libc.Sys, drac.log.Terminal(st.level) } {
        st.error = "Plugin is not an output format"
        let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
        drac.Code.index(.NotSupported).to_i32() + 1
    }
}

@export("DracPluginFormatted")
pub fn plugin_formatted(plugin: std.ffi.MutPtr<u8>, mut out: [u8]) -> i64 {
    let _ = plugin
    let _ = out
    0
}
"""

MODULE_EXPORTS_FORMAT = """
@export("DracPluginIsEnabled")
pub fn plugin_is_enabled(plugin: std.ffi.MutPtr<u8>) -> i32 {
    let _ = plugin
    0
}

@export("DracPluginCollect")
pub fn plugin_collect(plugin: std.ffi.MutPtr<u8>) -> i32 {
    let _ = plugin
    -1
}

@export("DracPluginReading")
pub fn plugin_reading(plugin: std.ffi.MutPtr<u8>, mut out: [u8]) -> i64 {
    let _ = plugin
    let _ = out
    0
}

@export("DracPluginFormat")
pub fn plugin_format(plugin: std.ffi.MutPtr<u8>, request: [u8]) -> i32 {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return drac.Code.index(.InternalError).to_i32() + 1 }
    provide { std.sys.Host, std.os.Libc, drac.libc.Sys, drac.log.Terminal(st.level) } {
        let status = format_state(mut st, request)
        let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
        status
    }
}

@export("DracPluginFormatted")
pub fn plugin_formatted(plugin: std.ffi.MutPtr<u8>, mut out: [u8]) -> i64 {
    let .Some(st) = std.hot.try_box_take<State>(plugin.raw()) else { return 0 }
    let n = drac.plugin.sdk.copy_out(st.formatted, mut out)
    let _ = std.hot.try_box_put<State>(plugin.raw(), move st)
    n
}
"""

NEW_MANIFEST_TEMPLATE = """{
  "name": "@NAME@",
  "description": "Describe what this plugin provides",
  "type": "info_provider",
  "platforms": ["all"]
}
"""

NEW_PACKAGE_TEMPLATE = """Package {
    name: "@NAME@"
    version: "0.1.0"
    src: "."
    deps: [
        Dep { name: "drac", allow_ffi: true, caps: [@CAPS@] }
    ]
    ffi: Ffi {}
}
"""

NEW_PLUGIN_TEMPLATE = """/// The `@NAME@` info provider.
namespace @NAME@

pub fn metadata() -> drac.PluginMeta {
    drac.PluginMeta {
        id: "@NAME@",
        name: "@LABEL@",
        version: "0.1.0",
        author: "Your Name",
        description: "Describe what this plugin provides",
        kind: .InfoProvider,
        needs_network: false,
        needs_filesystem: false,
        needs_admin: false,
        needs_caching: false,
        fields: ["value"],
    }
}

pub struct Plugin {
    enabled: bool = true,
    ready: bool = false,
    value: str = "",
}

pub fn Plugin.create() -> Plugin { Plugin {} }
pub fn Plugin.set_config(mut p: Plugin, toml: str) fails { drac.Error } { p.enabled = drac.plugin.enabled(toml) }
pub fn Plugin.initialize(mut p: Plugin, ctx: drac.plugin.Context, mut cache: drac.cache.Cache) fails { drac.Error } { p.ready = true }
pub fn Plugin.shutdown(mut p: Plugin) { p.ready = false }
pub fn Plugin.is_ready(p: Plugin) -> bool { p.ready }
pub fn Plugin.is_enabled(p: Plugin) -> bool { p.enabled }
pub fn Plugin.provider_id(p: Plugin) -> str { "@NAME@" }
pub fn Plugin.display_icon(p: Plugin) -> str { "  " }
pub fn Plugin.display_label(p: Plugin) -> str { "@LABEL@" }
pub fn Plugin.last_error(p: Plugin) -> Option<str> { .None }
pub fn Plugin.fields(p: Plugin) -> Vec<drac.FieldEntry> { [drac.FieldEntry { key: "value", value: .Text(p.value.clone()) }] }
pub fn Plugin.display_value(p: Plugin) -> str fails { drac.Error } { p.value.clone() }
pub fn Plugin.collect_data(mut p: Plugin, mut cache: drac.cache.Cache) fails { drac.Error } { p.value = "Hello from @NAME@" }
"""


def module(plugin_dir: Path, out_dir: Path) -> None:
    data = load_manifest(plugin_dir)
    name = manifest_name(plugin_dir, data)
    out_dir.mkdir(parents=True, exist_ok=True)
    pkg = f"{name}_module"
    rel = os.path.relpath(plugin_dir.resolve(), out_dir.resolve()).replace(os.sep, "/")
    symbols = ", ".join(f'"{symbol}"' for symbol in MODULE_SYMBOLS)
    package = (
        MODULE_PACKAGE_TEMPLATE.replace("@NAME@", name)
        .replace("@PKG@", pkg)
        .replace("@CAPS@", PLUGIN_CAPS)
        .replace("@PLUGIN@", rel)
        .replace("@SYMBOLS@", symbols)
    )
    info = data["type"] == "info_provider"
    source = (
        MODULE_HEADER.replace("@NAME@", name).replace("@PKG@", pkg)
        + (MODULE_MAKE_STATE_INFO if info else MODULE_MAKE_STATE_FORMAT).replace("@NAME@", name)
        + MODULE_START_STATE.replace("@NAME@", name)
        + (MODULE_COLLECT_STATE if info else MODULE_FORMAT_STATE)
        + MODULE_EXPORTS_COMMON
        + (MODULE_EXPORTS_INFO if info else MODULE_EXPORTS_FORMAT)
    )
    (out_dir / "package.blood").write_text(package, encoding="utf-8")
    (out_dir / "module.blood").write_text(source, encoding="utf-8")


def cmd_module(args: argparse.Namespace) -> None:
    module(Path(args.plugin_dir), Path(args.out_dir))


def cmd_new(args: argparse.Namespace) -> None:
    name = args.name
    if not valid_name(name):
        fail(f'invalid plugin name "{name}" (use lowercase letters, digits, underscores)')
    plugin_dir = Path(args.dir) / name
    if plugin_dir.exists():
        fail(f"{plugin_dir} already exists")
    label = name.replace("_", " ").title()

    def render(template: str) -> str:
        return template.replace("@NAME@", name).replace("@LABEL@", label).replace("@CAPS@", PLUGIN_CAPS)

    plugin_dir.mkdir(parents=True)
    (plugin_dir / "plugin.json").write_text(render(NEW_MANIFEST_TEMPLATE), encoding="utf-8")
    (plugin_dir / "package.blood").write_text(render(NEW_PACKAGE_TEMPLATE), encoding="utf-8")
    (plugin_dir / f"{name}.blood").write_text(render(NEW_PLUGIN_TEMPLATE), encoding="utf-8")

    print(f"Created plugin '{name}' in {plugin_dir}")
    print("Build Draconis++ with it compiled in, or as a library with --static none:")
    print(f"  ./build.sh --plugins {args.dir} OUTDIR")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    subparsers = parser.add_subparsers(dest="command", required=True)

    p_discover = subparsers.add_parser("discover", help="list plugins found in the given directories")
    p_discover.add_argument("dirs", nargs="*")
    p_discover.set_defaults(func=cmd_discover)

    p_info = subparsers.add_parser("info", help="print build info for a plugin directory")
    p_info.add_argument("plugin_dir")
    p_info.add_argument("--platform", required=True)
    p_info.set_defaults(func=cmd_info)

    p_registry = subparsers.add_parser("registry", help="generate the static plugin registration source")
    p_registry.add_argument("plugin_dirs", nargs="*")
    p_registry.set_defaults(func=cmd_registry)

    p_module = subparsers.add_parser("module", help="generate a run-time plugin package")
    p_module.add_argument("plugin_dir")
    p_module.add_argument("out_dir")
    p_module.set_defaults(func=cmd_module)

    p_configure = subparsers.add_parser("configure", help="set up a source tree for a build")
    p_configure.add_argument("tree")
    p_configure.add_argument("--static", default="default", help="plugins to compile in: names, default, all or none")
    p_configure.add_argument("--plugins", action="append", default=[], help="another folder with plugins")
    p_configure.add_argument("--libraries", help="Blood's source, for the libraries that come with it")
    p_configure.add_argument("--platform", default=host_platform(), help="linux, darwin or windows")
    p_configure.set_defaults(func=cmd_configure)

    p_new = subparsers.add_parser("new", help="scaffold a new plugin")
    p_new.add_argument("name")
    p_new.add_argument("--dir", required=True, help="root in which to create the plugin")
    p_new.set_defaults(func=cmd_new)

    args = parser.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
