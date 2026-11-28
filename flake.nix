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
            echo "  deploy to the Cardputer (owner-gated): TPMS_ALLOW_FLASH=1 nix run .#deploy -- cardputer"
            echo "  passive capture: python3 tools/tpms_capture.py capture --duration 60"
            echo "  help: .agentic-template/bin/project help"
          '';
          };
      });

      # Deploy target: flash the firmware to the Cardputer. Routes through the
      # canonical dispatcher (one contract: `project deploy`), which forwards
      # all arguments. Two gates: the script requires TPMS_ALLOW_FLASH=1, and
      # opencode.jsonc prompts the human before any agent-run flash-shaped shell
      # command (best-effort ask layer; the script gate stays primary).
      apps = forAllSystems (system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          tpmsDeploy = pkgs.writeShellScriptBin "tpms-deploy" ''
            set -euo pipefail
            root="''${FLAKE_ROOT:-$(git rev-parse --show-toplevel 2>/dev/null || true)}"
            if [ -z "''${root}" ]; then
              echo "tpms-deploy: run from inside the cardputer-tpms repository" >&2
              exit 2
            fi
            cd "$root"
            if [ ! -x ".agentic-template/bin/project" ]; then
              echo "tpms-deploy: $root is not the cardputer-tpms repository" >&2
              exit 2
            fi
            export PATH="${pkgs.git}/bin:${pkgs.python3}/bin:${pkgs.platformio}/bin:$PATH"
            exec .agentic-template/bin/project deploy "$@"
          '';
        in {
          deploy = {
            type = "app";
            program = "${tpmsDeploy}/bin/tpms-deploy";
          };
        });
    };
}
