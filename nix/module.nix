# SPDX-License-Identifier: MIT
{
  config,
  lib,
  pkgs,
  ...
}:
let
  cfg = config.services.cuptime;
in
{
  options.services.cuptime = {
    enable = lib.mkEnableOption "cuptime, a tracker for historical system uptime";
    package = lib.mkOption {
      type = lib.types.package;
      default = pkgs.callPackage ./package.nix { };
      defaultText = lib.literalMD "`cuptime` from this flake, built with the system's `pkgs`";
      description = "The cuptime package to use.";
    };
  };

  config = lib.mkIf cfg.enable {
    environment.systemPackages = [ cfg.package ];

    users.users.cuptime = {
      description = "cuptime system uptime tracker";
      isSystemUser = true;
      group = "cuptime";
      home = "/var/lib/cuptime";
    };
    users.groups.cuptime = { };

    # The units come from the package, but NixOS ignores their [Install] section
    systemd.packages = [ cfg.package ];
    systemd.services.cuptime.wantedBy = [ "multi-user.target" ];
    systemd.timers.cuptime.wantedBy = [ "timers.target" ];
  };
}
