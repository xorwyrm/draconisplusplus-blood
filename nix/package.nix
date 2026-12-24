# The fastest build (see ../build-fast.sh), or with `pluginMode = "dynamic"` a program that loads
# plugins when it runs, with the C library and headers (see ../build.sh). `settings` holds what
# config.toml would, compiled in; without it the program reads config.toml.
{
  lib,
  stdenvNoCC,
  symlinkJoin,
  formats,
  installShellFiles,
  hwdata,
  llvmPackages,
  musl,
  python3Minimal,
  blood,
  settings ? null,
  pluginMode ? "static",
  # Names, "all", or "default" for those that aren't optional. In static mode the other plugins are left out, in dynamic mode they're libraries.
  staticPlugins ? lib.optional (pluginMode == "static") "default",
  # Folders, and packages, that hold one folder per plugin.
  pluginDirs ? [],
  pluginPackages ? [],
}: let
  sysroot = symlinkJoin {
    name = "musl-sysroot";
    paths = [musl musl.dev];
  };
  buildTools = [blood llvmPackages.clang llvmPackages.lld llvmPackages.llvm python3Minimal];
  env = {
    BLOOD_CC = lib.getExe llvmPackages.clang;
    BLOOD_MUSL_SYSROOT = "${sysroot}";
    BLOOD_SOURCE = "${blood.std}"; # The libraries that come with Blood; the build can't download them.
  };
  config = (formats.toml {}).generate "config.toml" settings;
  static =
    if staticPlugins == []
    then "none"
    else lib.concatStringsSep "," staticPlugins;
  pluginArgs = lib.escapeShellArgs (["--static" static] ++ lib.concatMap (root: ["--plugins" "${root}"]) (pluginDirs ++ pluginPackages));
  buildCommand =
    if pluginMode == "dynamic"
    then "./build.sh ${pluginArgs} ${lib.optionalString (settings != null) "--config ${config}"} out"
    else "./build-fast.sh ${pluginArgs} ${if settings == null then "none" else config} out/bin";
in
  assert lib.assertOneOf "pluginMode" pluginMode ["static" "dynamic"];
  stdenvNoCC.mkDerivation {
    pname = "draconis-blood";
    version = "0.1.0";

    src = lib.fileset.toSource {
      root = ../.;
      fileset = lib.fileset.unions [../build.sh ../build-fast.sh ../workspace.blood ../c-api ../core ../include ../plugins ../tools/plugin_helper.py];
    };

    nativeBuildInputs = [installShellFiles] ++ buildTools;
    inherit env;

    postPatch = ''
      patchShebangs build.sh build-fast.sh tools
      substituteInPlace core/src/Lib/probe/gpu.blood \
        --replace-fail /run/current-system/sw/share/pci.ids ${hwdata}/share/hwdata/pci.ids
    '';

    buildPhase = ''
      runHook preBuild
      export HOME=$TMPDIR
      ${buildCommand}
      runHook postBuild
    '';

    # Also under the name of the program it replaces.
    installPhase = ''
      runHook preInstall
      cp -r out $out
      ln -s draconis-blood $out/bin/draconis++
      installShellCompletion --cmd draconis++ \
        --bash <(out/bin/draconis-blood --generate-completions bash) \
        --fish <(out/bin/draconis-blood --generate-completions fish) \
        --zsh <(out/bin/draconis-blood --generate-completions zsh)
      runHook postInstall
    '';

    # Already stripped; doing it again moves the code out of the order that makes it start fast.
    dontStrip = true;
    dontPatchELF = true;

    passthru = {inherit buildTools env;};

    meta = {
      description = "System information tool, Draconis++ rewritten in Blood";
      mainProgram = "draconis-blood";
      platforms = ["x86_64-linux"];
    };
  }
