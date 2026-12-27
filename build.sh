#!/usr/bin/env bash
#
# Build custom_glogg for a given platform.
#
#   ./build.sh linux [debug]   native Linux build      -> dist/linux/custom_glogg
#   ./build.sh win   [debug]   Windows x86_64 (MinGW)  -> dist/win/custom_glogg.exe (+ DLLs)
#   ./build.sh clean           remove all build outputs
#
# Environment variables:
#   USE_DOCKER=1|0   linux: force (1) or forbid (0) the Docker build.
#                    By default the host toolchain is used when Qt5 and the
#                    Boost.ProgramOptions headers are available, Docker otherwise.
#                    win: the build always runs in Docker (Fedora MinGW image).
#   JOBS=N           parallel make jobs (default: nproc)
#   VERSION=x.y.z    version string embedded into the binary
#   OUTPUT_NAME=name name of the produced executable (default: custom_glogg)

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"

OUTPUT_NAME="${OUTPUT_NAME:-custom_glogg}"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"
VERSION="${VERSION:-$(git describe --tags --always --dirty 2>/dev/null || echo unknown)}"

usage() {
    sed -n '3,15p' "$0" | sed 's/^# \{0,1\}//'
    exit 1
}

log() { printf '\033[1;34m==> %s\033[0m\n' "$*"; }
die() { printf '\033[1;31merror: %s\033[0m\n' "$*" >&2; exit 1; }

PLATFORM="${1:-}"
MODE="${2:-release}"
case "$MODE" in release|debug) ;; *) usage ;; esac

# --------------------------------------------------------------------------
# Helpers
# --------------------------------------------------------------------------

docker_image() {   # $1 = dockerfile, $2 = tag, rest = extra build args
    local file="$1" tag="$2"; shift 2
    command -v docker >/dev/null || die "docker is required for this build"
    log "Preparing Docker image $tag"
    docker build -q -t "$tag" -f "docker/$file" "$@" docker >/dev/null
}

docker_run() {     # $1 = image, rest = command
    local image="$1"; shift
    docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp \
        -e JOBS="$JOBS" -e OUTPUT_NAME="$OUTPUT_NAME" -e VERSION="$VERSION" -e MODE="$MODE" \
        -v "$ROOT":/src -w /src "$image" "$@"
}

host_linux_ok() {
    command -v qmake >/dev/null && command -v make >/dev/null && command -v g++ >/dev/null \
        && qmake -query QT_VERSION 2>/dev/null | grep -q '^5\.' \
        && echo '#include <boost/program_options.hpp>' | g++ -x c++ -fsyntax-only - 2>/dev/null
}

# --------------------------------------------------------------------------
# Inner build steps (run on the host or inside a container)
# --------------------------------------------------------------------------

inner_linux() {
    local bdir="build/linux-$MODE"
    mkdir -p "$bdir" dist/linux
    ( cd "$bdir"
      qmake "$ROOT/glogg.pro" CONFIG+="$MODE" GLOGG_VERSION="$VERSION"
      make -j"$JOBS" )
    install -m 755 "$bdir/$MODE/custom_glogg" "dist/linux/$OUTPUT_NAME"
    # Keep the scenarios and topics of the user
    [ -e dist/linux/scenario.txt ] || install -m 644 scenario.txt dist/linux/
    [ -e dist/linux/repetition.txt ] || install -m 644 repetition.txt dist/linux/
    log "Done: dist/linux/$OUTPUT_NAME"
}

inner_win() {
    local bdir="build/win-$MODE" out="dist/win"
    local sysroot=/usr/x86_64-w64-mingw32/sys-root/mingw
    mkdir -p "$bdir"
    # Keep the scenarios and topics of the user
    mkdir -p "$out"
    [ -e "$out/scenario.txt" ] || cp scenario.txt "$out/"
    [ -e "$out/repetition.txt" ] || cp repetition.txt "$out/"
    find "$out" -mindepth 1 -maxdepth 1 ! -name scenario.txt ! -name repetition.txt -exec rm -rf {} +
    mkdir -p "$out/platforms" "$out/styles"
    ( cd "$bdir"
      x86_64-w64-mingw32-qmake-qt5 "$ROOT/glogg.pro" \
          CONFIG+="$MODE no-dbus" GLOGG_VERSION="$VERSION" \
          BOOST_LIB_SUFFIX="-mt-x64"
      make -j"$JOBS" )
    cp "$bdir/$MODE/custom_glogg.exe" "$out/$OUTPUT_NAME.exe"
    cp "$sysroot/lib/qt5/plugins/platforms/qwindows.dll" "$out/platforms/"
    if [ -f "$sysroot/lib/qt5/plugins/styles/qwindowsvistastyle.dll" ]; then
        cp "$sysroot/lib/qt5/plugins/styles/qwindowsvistastyle.dll" "$out/styles/"
    fi

    # Recursively copy every non-system DLL the executable and plugins need.
    local queue=("$out/$OUTPUT_NAME.exe" "$out"/platforms/*.dll "$out"/styles/*.dll) seen=" "
    while [ ${#queue[@]} -gt 0 ]; do
        local f="${queue[0]}"; queue=("${queue[@]:1}")
        [ -f "$f" ] || continue
        local dll
        for dll in $(x86_64-w64-mingw32-objdump -p "$f" | awk '/DLL Name:/ {print $3}'); do
            case "$seen" in *" ${dll,,} "*) continue ;; esac
            seen+="${dll,,} "
            if [ -f "$sysroot/bin/$dll" ]; then
                cp "$sysroot/bin/$dll" "$out/"
                queue+=("$out/$dll")
            fi
        done
    done
    cat > "$out/qt.conf" <<'EOF'
[Paths]
Plugins = .
EOF
    log "Done: $out/$OUTPUT_NAME.exe (+ $(ls "$out"/*.dll | wc -l) DLLs)"
}

# --------------------------------------------------------------------------
# Entry points
# --------------------------------------------------------------------------

case "$PLATFORM" in
    __inner_linux) inner_linux ;;
    __inner_win)   inner_win ;;

    linux)
        log "Building custom_glogg $VERSION for Linux ($MODE)"
        if [ "${USE_DOCKER:-}" != 1 ] && host_linux_ok; then
            log "Using host toolchain"
            inner_linux
        elif [ "${USE_DOCKER:-}" = 0 ]; then
            die "host toolchain incomplete; install: qtbase5-dev qtbase5-dev-tools libboost-program-options-dev"
        else
            base="ubuntu:26.04"
            if [ -r /etc/os-release ]; then
                os="$( . /etc/os-release; echo "${ID:-}:${VERSION_ID:-}" )"
                case "$os" in ubuntu:?*|debian:?*) base="$os" ;; esac
            fi
            log "Host toolchain incomplete, building in Docker ($base)"
            docker_image Dockerfile.linux glogg-build-linux --build-arg BASE_IMAGE="$base"
            docker_run glogg-build-linux ./build.sh __inner_linux "$MODE"
        fi
        ;;

    win|windows)
        log "Building custom_glogg $VERSION for Windows x86_64 ($MODE)"
        docker_image Dockerfile.win glogg-build-win
        docker_run glogg-build-win ./build.sh __inner_win "$MODE"
        ;;

    clean)
        rm -rf build dist
        log "Cleaned"
        ;;

    *) usage ;;
esac
