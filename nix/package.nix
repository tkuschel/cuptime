# SPDX-License-Identifier: MIT
{
  lib,
  stdenv,
  sqlite,
  python3,
}:
let
  fs = lib.fileset;
  # release.sh keeps the version in cuptime.h up to date
  versionLine =
    lib.findFirst (lib.hasInfix " CUPTIME_VERSION[] = ") (throw "no CUPTIME_VERSION in cuptime.h")
      (lib.splitString "\n" (builtins.readFile ./../cuptime.h));
  version = lib.head (builtins.match ".*\"([^\"]+)\";.*" versionLine);
in
stdenv.mkDerivation (finalAttrs: {
  strictDeps = true;
  __structuredAttrs = true;
  pname = "cuptime";
  inherit version;
  src = fs.toSource {
    root = ./..;
    fileset = fs.intersection (fs.gitTracked ./..) (
      fs.unions (
        [
          ./../completions
          ./../systemd
          ./../LICENSE
          ./../Makefile
          ./../cuptime.1
          ./../cuptime.h
          ./../db.c
          ./../display.c
          ./../main.c
        ]
        ++ lib.optionals finalAttrs.doCheck [
          ./../tests
        ]
      )
    );
  };
  buildInputs = [
    sqlite
  ];
  nativeCheckInputs = [
    python3
    sqlite
  ];
  enableParallelBuilding = true;
  makeFlags = [
    "PREFIX=${placeholder "out"}"
    "BUILD_INFO=${finalAttrs.version}"
  ];
  doCheck = true;
  checkTarget = "test";
  postInstall = ''
    install -Dm644 LICENSE "$out/share/licenses/cuptime/LICENSE"
  '';
  meta = {
    description = "Fast, lightweight C replacement for tuptime, a historical system uptime tracker";
    homepage = "https://github.com/tkuschel/cuptime";
    license = lib.licenses.mit;
    mainProgram = "cuptime";
    platforms = lib.platforms.linux;
  };
})
