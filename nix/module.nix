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
    # The defaults are the values of systemd/cuptime.timer
    timer = {
      onCalendar = lib.mkOption {
        type = with lib.types; either nonEmptyStr (nonEmptyListOf nonEmptyStr);
        default = "*:0/5";
        example = "hourly";
        description = ''
          When to sync the database, as one or more calendar events, see
          {manpage}`systemd.time(7)`.
        '';
      };
      accuracySec = lib.mkOption {
        type = lib.types.nonEmptyStr;
        default = "15s";
        example = "1min";
        description = ''
          How much the sync may be delayed, see `AccuracySec=` in
          {manpage}`systemd.timer(5)`.
        '';
      };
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
    systemd.timers.cuptime = {
      wantedBy = [ "timers.target" ];
      timerConfig = {
        # OnCalendar= adds up, the empty string clears the packaged schedule
        OnCalendar = [ "" ] ++ lib.toList cfg.timer.onCalendar;
        AccuracySec = cfg.timer.accuracySec;
      };
    };
  };
}
