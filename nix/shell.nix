# SPDX-License-Identifier: MIT
{
  mkShell,
  cuptime,
}:
mkShell {
  inputsFrom = [
    cuptime
  ];
}
