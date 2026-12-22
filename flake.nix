{
  description = "OpenMare — open-source reimplementation of Patrician III (educational RE / preservation)";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs = { self, nixpkgs, flake-utils }:
    flake-utils.lib.eachDefaultSystem (system:
      let
        pkgs = import nixpkgs { inherit system; };

        # 32-bit mingw cross-compiler — Patrician3.exe is 32-bit Win32 PE,
        # MSVC 6 era, MFC42-linked, DirectDraw/ddraw.dll for rendering.
        mingw32 = pkgs.pkgsCross.mingw32.buildPackages;

        # Dear ImGui source for the native Trace Studio viewer
        # (tools/trace_studio_native/viewer) — compiled into the 32-bit viewer.exe
        # with the Win32 + DX9 backends. Pinned as source (not a built lib) so the
        # Makefile compiles it for the i686 target; point at it via $IMGUI_SRC.
        imguiSrc = pkgs.imgui.src;

        # Python environment for tooling. Same shape as openrecet so the
        # same authoring habits transfer:
        #   - pillow / numpy / scikit-image / opencv4 for frame work
        #   - frida 17.x for the Windows-side instrumentation
        #   - construct for binary-format parsers (CPR archives, .rou, etc.)
        #   - rich for nicer CLI output
        pythonEnv = pkgs.python3.withPackages (ps: with ps; [
          pillow
          numpy
          scikit-image
          opencv4
          pytest
          pytest-xdist
          pyyaml
          construct
          rich
          frida-python
        ]);

      in {
        devShells.default = pkgs.mkShell {
          name = "openmare-dev";

          packages = with pkgs; [
            # ── reverse engineering ───────────────────────────────────
            ghidra
            radare2
            rizin
            cutter
            imhex
            hexyl
            bvi
            file
            binutils          # nm, objdump, strings
            icoutils          # wrestool/icotool — extract resources from PE

            # ── dynamic analysis / instrumentation ────────────────────
            # frida-tools is the CLI. frida-server.exe runs on the Windows
            # host (we connect to cutestation.soy:27042 by name — the WSL2
            # firewall blocks 127.0.0.1 loopback to the host; same setup
            # openrecet uses). We do NOT bundle wine: Patrician3.exe
            # runs via WSLInterop on the actual Windows host, which gives
            # us real ddraw + mss32 + bink with zero setup. See docs/archive/PLAN.md.
            frida-tools

            # ── build toolchain (32-bit Win32 target) ─────────────────
            mingw32.gcc       # i686-w64-mingw32-gcc — produces Win32 PE
            mingw32.binutils
            gnumake
            cmake
            ninja
            pkg-config

            # ── headless testing ──────────────────────────────────────
            # No xvfb / scrot — the exe runs via WSLInterop on the host
            # Windows desktop with --hide-window from the Frida agent, and
            # frame capture happens inside the engine via DDraw surface
            # locks (or, for our reimpl, an explicit --capture-to flag).
            ffmpeg            # frame extraction from any video captures

            # ── image/asset processing ────────────────────────────────
            imagemagick
            pngquant
            optipng

            # ── python ────────────────────────────────────────────────
            pythonEnv

            # ── docs / reporting ──────────────────────────────────────
            pandoc

            # ── general dev ────────────────────────────────────────────
            git
            git-lfs
            jq
            ripgrep
            fd
            bat
            tree

            # ── JS syntax-checker for the Frida agent ─────────────────
            # The agent (`tools/frida/openmare-agent.js`) runs inside the
            # Frida QuickJS runtime on the Windows host; we never ship it
            # through node. But node's `--check` parser catches strict-mode
            # violations and basic syntax errors offline so we don't
            # discover them at spawn time as a `frida-error` event.
            # Usage: `node --check tools/frida/openmare-agent.js`
            nodejs-slim
          ];

          shellHook = ''
            export OPENMARE_ROOT=$PWD
            export OPENMARE_GAME_DIR="/mnt/c/GOG Games/Patrician 3"

            # Propagate OPENMARE_GAME_DIR across the WSL→Windows boundary
            # so .exes launched via WSLInterop can see it. The /p flag asks
            # WSL to auto-translate /mnt/X/... to X:\... when crossing into
            # Windows, so the .exe gets a native Windows path with no
            # client-side translation needed.
            export WSLENV="''${WSLENV:+$WSLENV:}OPENMARE_GAME_DIR/p"

            # mingw cross-compiler convenience aliases.
            export MINGW_CC=i686-w64-mingw32-gcc
            export MINGW_AR=i686-w64-mingw32-ar
            export MINGW_STRIP=i686-w64-mingw32-strip

            # Dear ImGui source + nlohmann/json headers for the native Trace Studio
            # viewer (tools/trace_studio_native/viewer/Makefile points here).
            export IMGUI_SRC=${imguiSrc}
            export NLOHMANN_JSON_INC=${pkgs.nlohmann_json}/include

            # Same Frida instance the openrecet sibling project uses.
            # cutestation.soy:27042 is the standing frida-server (always up on
            # the Windows host). We reach the host by name, not 127.0.0.1: the
            # WSL2 Hyper-V firewall blocks the loopback to the host, so a
            # literal localhost default times out. Override if you run a
            # separate instance for OpenMare specifically.
            export OPENMARE_FRIDA_REMOTE="''${OPENMARE_FRIDA_REMOTE:-cutestation.soy:27042}"

            echo "openmare dev shell ready"
            echo "  game dir:    $OPENMARE_GAME_DIR"
            echo "  mingw cc:    $(command -v $MINGW_CC || echo '(missing)')"
            echo "  frida:       $OPENMARE_FRIDA_REMOTE (Windows host)"
            echo "  exe runs via WSLInterop (no wine)"
            echo ""
            echo "Bootstrap: ./tools/setup.sh"
          '';
        };

        # Package output: the openmare.exe binary cross-compiled with mingw32.
        # Stub — wired up properly once src/ has a buildable program.
        packages.openmare = pkgs.stdenv.mkDerivation {
          pname = "openmare";
          version = "0.0.0-dev";
          src = ./src;

          nativeBuildInputs = [ mingw32.gcc mingw32.binutils pkgs.gnumake ];

          buildPhase = ''
            echo "openmare build stub — src/ not yet populated"
            mkdir -p $out/bin
            touch $out/bin/openmare.exe
          '';

          installPhase = "true";

          meta = with pkgs.lib; {
            description = "Open-source drop-in for Patrician3.exe (educational/preservation)";
            license = licenses.mit;
            platforms = [ "x86_64-linux" ];
          };
        };
      });
}
