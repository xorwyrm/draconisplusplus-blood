{
  description = "Draconis++ in Blood";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = {
    self,
    nixpkgs,
  }: let
    system = "x86_64-linux";
    pkgs = nixpkgs.legacyPackages.${system};
    blood = pkgs.callPackage ./nix/blood.nix {};
    draconis-blood = pkgs.callPackage ./nix/package.nix {inherit blood;};
  in {
    packages.${system} = {
      inherit blood draconis-blood;
      default = draconis-blood;
    };

    homeModules.default = import ./nix/module.nix self;

    # Everything `blood build`, `blood test` and `build-fast.sh` need.
    devShells.${system}.default = pkgs.mkShellNoCC {
      packages = draconis-blood.buildTools ++ [pkgs.gitMinimal];
      env = draconis-blood.passthru.env;
    };
  };
}
