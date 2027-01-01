# SPDX-License-Identifier: MIT
{
  description = "Fast, lightweight C replacement for tuptime, a historical system uptime tracker";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";
    flakelight.url = "github:nix-community/flakelight";
    flakelight.inputs.nixpkgs.follows = "nixpkgs";
  };

  outputs =
    { flakelight, ... }@inputs:
    flakelight ./. {
      inherit inputs;
      # rejects the kernel style alignment (tabs, then spaces) of the C code
      flakelight.editorconfig = false;
      devShell = pkgs: {
        overrideShell = pkgs.callPackage ./nix/shell.nix { };
      };
      packages = {
        cuptime = pkgs: pkgs.default;
      };
      nixosModule = ./nix/module.nix;
      checks.nixos-module = pkgs: pkgs.callPackage ./nix/test.nix { };
    };
}
