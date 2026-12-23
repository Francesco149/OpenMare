# The development shell: a 32-bit mingw cross-compiler and Python for tools/. Enter it with `nix develop`.
# The build steps: docs/plans/mass-port.md "Commands". Not provided here: IDA Pro with the x86 decompiler, wine, and the game.
{
  description = "OpenMare: the Patrician III engine in C (reverse engineering, game preservation)";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs = { self, nixpkgs, flake-utils }:
    flake-utils.lib.eachDefaultSystem (system:
      let
        pkgs = import nixpkgs { inherit system; };

        # Patrician3.exe is a 32-bit Win32 program (Visual C++ 6, static MFC): so is everything built here
        mingw32 = pkgs.pkgsCross.mingw32.buildPackages;

        # what building and packing loader/ needs besides the cross-compiler
        loaderEnv = ''
          # loader/: LuaJIT's source; the tool that builds it runs here and must be 32-bit like its target
          export LUAJIT_SRC=${pkgs.luajit.src}
          export LUAJIT_HOST_CC=${pkgs.pkgsi686Linux.buildPackages.gcc}/bin/gcc
          # loader/tools/pack.py takes the licence of the runtime that is linked in from its source
          export MINGW_W64_SRC=${pkgs.pkgsCross.mingw32.windows.mingw_w64.src}
        '';

        pythonEnv = pkgs.python3.withPackages (ps: with ps; [
          capstone          # tools/port: reads retail's machine code
          unicorn           # tools/port/lockstep.py: runs it, beside ours
          pillow
          numpy
          scikit-image
          opencv4
          construct         # tools/extract: the game's file formats
          pyyaml
          rich
          pytest
          pytest-xdist
        ]);
      in {
        devShells.default = pkgs.mkShell {
          name = "openmare-dev";

          packages = with pkgs; [
            mingw32.gcc       # i686-w64-mingw32-gcc
            mingw32.binutils
            gnumake
            pkg-config
            pythonEnv

            binutils          # nm, objdump, strings
            icoutils          # resources of a PE file
            hexyl
            file

            ffmpeg            # films of a replay
            imagemagick       # contact sheets
            git
            jq
            ripgrep
          ];

          shellHook = ''
            export OPENMARE_ROOT=$PWD
            export MINGW_CC=i686-w64-mingw32-gcc
            export MINGW_AR=i686-w64-mingw32-ar
            export MINGW_STRIP=i686-w64-mingw32-strip
            # headers for tools/trace_studio_native/viewer
            export IMGUI_SRC=${pkgs.imgui.src}
            export NLOHMANN_JSON_INC=${pkgs.nlohmann_json}/include
          '' + loaderEnv;
        };

        # loader/ alone (.github/workflows/loader.yml): `nix develop .#loader`
        devShells.loader = pkgs.mkShell {
          name = "openmare-loader";
          packages = [ mingw32.gcc mingw32.binutils pkgs.gnumake pkgs.python3 pkgs.git ];
          shellHook = loaderEnv;
        };
      });
}
