# Home Manager module: `programs.draconis-blood`.
self: {
  config,
  lib,
  pkgs,
  ...
}: let
  cfg = config.programs.draconis-blood;

  # The C++ module writes `autoWrap` in layout rows, config.toml `auto_wrap`.
  renameRow = row:
    removeAttrs row ["autoWrap"]
    // lib.optionalAttrs (row ? autoWrap) {auto_wrap = row.autoWrap;};
  renameGroup = group: group // lib.optionalAttrs (group ? rows) {rows = map renameRow group.rows;};
  settings =
    if cfg.settings ? ui.layout
    then cfg.settings // {ui = cfg.settings.ui // {layout = map renameGroup cfg.settings.ui.layout;};}
    else cfg.settings;

  package = cfg.package.override ({
      inherit settings;
      inherit (cfg) pluginMode pluginDirs pluginPackages;
    }
    // lib.optionalAttrs (cfg.staticPlugins != null) {inherit (cfg) staticPlugins;});
in {
  options.programs.draconis-blood = {
    enable = lib.mkEnableOption "Draconis++ in Blood, as `draconis-blood` and `draconis++`";

    settings = lib.mkOption {
      type = lib.types.nullOr (pkgs.formats.toml {}).type;
      default = null;
      description = ''
        What config.toml would hold, compiled into the program. Left out, the program reads
        `~/.config/draconis++/config.toml`. API keys given here end up in the Nix store.

        A layout written for the C++ module works here too: rows may say `autoWrap` for `auto_wrap`.
      '';
      example = lib.literalExpression ''
        {
          general.name = "Bit";
          packages.enabled = ["nix"];
          plugins.weather = {
            enabled = true;
            provider = "openmeteo";
            units = "imperial";
            coords = { lat = 40.7; lon = -74.0; };
          };
          ui.layout = [
            { name = "intro"; rows = [{ key = "date"; } { key = "plugin.weather"; }]; }
          ];
        }
      '';
    };

    pluginMode = lib.mkOption {
      type = lib.types.enum ["static" "dynamic"];
      default = "static";
      description = ''
        `static` compiles plugins in, for the fastest program. `dynamic` builds a program that loads
        those not in `staticPlugins` when it runs.
      '';
    };

    staticPlugins = lib.mkOption {
      type = lib.types.nullOr (lib.types.listOf lib.types.str);
      default = null;
      description = ''
        Names of the plugins to compile in. `"all"` stands for every plugin, and `"default"` for those
        that aren't optional, which is what static mode uses when this is left out. In dynamic mode,
        that's none. In static mode, plugins that aren't listed don't exist in the program.
      '';
      example = lib.literalExpression ''["default" "container_info"]'';
    };

    pluginDirs = lib.mkOption {
      type = lib.types.listOf lib.types.path;
      default = [];
      description = "Folders with more plugins, one folder per plugin, each with a plugin.json.";
      example = lib.literalExpression "[./my-draconis-plugins]";
    };

    pluginPackages = lib.mkOption {
      type = lib.types.listOf lib.types.package;
      default = [];
      description = "Packages with more plugins, laid out like `pluginDirs`.";
    };

    package = lib.mkOption {
      type = lib.types.package;
      default = self.packages.${pkgs.stdenv.hostPlatform.system}.default;
      defaultText = lib.literalExpression "draconis-blood";
      description = "The package to build with `settings`.";
    };
  };

  config = lib.mkIf cfg.enable {
    home.packages = [package];
    home.sessionVariables = lib.optionalAttrs (cfg.pluginMode == "dynamic") {
      DRAC_PLUGIN_PATH = "${package}/lib/draconis++/plugins";
    };
  };
}
