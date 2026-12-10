# SPDX-License-Identifier: MIT
# Wraps the release tarball:
#   nix-build -E 'with import <nixpkgs> {}; callPackage ./package.nix { src = ./syrax-X-linux-x86_64.tar.xz; version = "X"; }'
{ lib, stdenv, autoPatchelfHook, wayland, libxkbcommon, vulkan-loader, src, version }:

stdenv.mkDerivation {
  pname = "syrax";
  inherit src version;

  nativeBuildInputs = [ autoPatchelfHook ];
  buildInputs = [ stdenv.cc.cc.lib wayland libxkbcommon vulkan-loader ];
  runtimeDependencies = [ vulkan-loader ];
  dontStrip = true;

  installPhase = ''
    runHook preInstall
    mkdir -p $out
    cp -r bin lib share $out/
    echo managed > $out/share/syrax/INSTALL_FORMAT   # Nix updates it, not Syrax
    runHook postInstall
  '';

  meta = {
    description = "Offline LaTeX editor with live PDF preview";
    homepage = "https://github.com/fus0g/syrax";
    license = lib.licenses.mit;
    platforms = [ "x86_64-linux" ];
    mainProgram = "syrax";
  };
}
