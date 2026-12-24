# The Blood compiler, from its release archive.
{
  lib,
  stdenv,
  fetchFromGitHub,
  fetchurl,
  patchelf,
  llvmPackages,
}:
stdenv.mkDerivation (finalAttrs: {
  pname = "blood";
  version = "0.0.21";

  src = fetchurl {
    url = "https://github.com/anomalyco/blood/releases/download/v${finalAttrs.version}/blood-${finalAttrs.version}-linux-x86_64.tar.gz";
    sha256 = "d04da5052614a835d88a8b8f8e6a49d1a0351bdb8d20b0428f71d397247ab53c";
  };
  sourceRoot = ".";

  # Blood's source: its standard library, and the libraries package.nix uses.
  std = fetchFromGitHub {
    owner = "anomalyco";
    repo = "blood";
    tag = "v${finalAttrs.version}";
    hash = "sha256-nAwCPF72hfZpBt4WI1nAnGF8cLv1bdAKvuy/AJFdlBw=";
  };

  nativeBuildInputs = [patchelf llvmPackages.clang llvmPackages.lld];

  # The compiler only accepts a standard library built by the very same executable, so changing its
  # interpreter means building that again.
  buildPhase = ''
    runHook preBuild
    patchelf --set-interpreter "$(cat $NIX_CC/nix-support/dynamic-linker)" blood
    rm -r std-store
    cp -r --no-preserve=mode $std checkout
    (cd checkout && HOME=$TMPDIR BLOOD_DAEMON=0 BLOOD_CC=${lib.getExe llvmPackages.clang} ../blood build --std-store ../std-store)
    runHook postBuild
  '';

  # Blood finds its standard library next to its executable.
  installPhase = ''
    runHook preInstall
    mkdir -p $out/lib/blood $out/bin
    cp -r blood std-store share $out/lib/blood
    ln -s ../lib/blood/blood $out/bin/blood
    runHook postInstall
  '';
  dontFixup = true;

  meta = {
    description = "Compiler for the Blood programming language";
    homepage = "https://blood-lang.org";
    license = lib.licenses.mit;
    mainProgram = "blood";
    platforms = ["x86_64-linux"];
    sourceProvenance = [lib.sourceTypes.binaryNativeCode];
  };
})
