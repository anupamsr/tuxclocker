let
  sources = import ./npins;
  pkgs =
    if (builtins.pathExists ./npins)
    then import sources.nixpkgs {}
    else import <nixpkgs> {};
in with pkgs;
  libsForQt5.callPackage ./default.nix {
    libXNVCtrl = linuxPackages.nvidia_x11.settings.libXNVCtrl;
    nvidia_x11 = linuxPackages.nvidia_x11;
  }
