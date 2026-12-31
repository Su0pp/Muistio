{
  description = "Muistio, a Markdown notes app";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { self, nixpkgs }:
    let
      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];
      forAll = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
    in
    {
      packages = forAll (pkgs: rec {
        muistio = pkgs.callPackage ./nix/package.nix { };
        default = muistio;
      });
      overlays.default = final: _: { muistio = final.callPackage ./nix/package.nix { }; };
      devShells = forAll (
        pkgs:
        let
          inherit (self.packages.${pkgs.stdenv.hostPlatform.system}) muistio;
        in
        {
          # A build made with CMake isn't wrapped, so the shell says where Qt's parts and the dictionaries are
          default = pkgs.mkShell {
            inputsFrom = [ muistio ];
            inherit (muistio) QT_PLUGIN_PATH NIXPKGS_QT6_QML_IMPORT_PATH;
            DICPATH = muistio.hunspellPath;
            VOIKKO_DICTIONARY_PATH = muistio.voikkoPath;
          };
        }
      );
      # Builds it and starts it: nix flake check
      checks = forAll (pkgs: {
        inherit (self.packages.${pkgs.stdenv.hostPlatform.system}) muistio;
      });
      formatter = forAll (pkgs: pkgs.nixfmt);
    };
}
