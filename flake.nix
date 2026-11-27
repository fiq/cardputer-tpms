{
  description = "AI-first project template development shell and checks";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = f:
        builtins.listToAttrs (map (system: {
          name = system;
          value = f system;
        }) systems);
    in {
      checks = forAllSystems (system: {
        repo-contract =
          let
            pkgs = nixpkgs.legacyPackages.${system};
          in
            pkgs.runCommand "repo-contract" {
              nativeBuildInputs = [ pkgs.bash pkgs.python3 ];
            } ''
              cp -r ${self} source
              chmod -R u+w source
              cd source
              patchShebangs .agentic-template/bin
              .agentic-template/bin/project check
              touch $out
            '';
        context-router-tests =
          let
            pkgs = nixpkgs.legacyPackages.${system};
          in
            pkgs.runCommand "context-router-tests" {
              nativeBuildInputs = [ pkgs.python3 ];
            } ''
              cp -r ${self} source
              chmod -R u+w source
              cd source
              patchShebangs .agentic-template/bin
              .agentic-template/bin/project context test
              touch $out
            '';
      });

      devShells = forAllSystems (system: {
        default =
          let
            pkgs = nixpkgs.legacyPackages.${system};
          in
            pkgs.mkShell {
            packages = [
              pkgs.git
              pkgs.jq
              pkgs.python3
              pkgs.ripgrep
              # cardputer-tpms host toolchain
              pkgs.cmake
              pkgs.gcc
              pkgs.bluez
              pkgs.platformio
            ];

          shellHook = ''
            echo "cardputer-tpms dev shell"
            echo "  host build/test: .agentic-template/bin/project test"
            echo "  firmware (build only, downloads toolchain): TPMS_BUILD_FIRMWARE=1 .agentic-template/bin/project build"
            echo "  passive capture: python3 tools/tpms_capture.py capture --duration 60"
            echo "  help: .agentic-template/bin/project help"
          '';
          };
      });
    };
}
