#!/bin/bash
# Installs what Initial Conditions needs to build and test on Ubuntu 24.04.
# Safe to run again: what is already there is skipped.
set -euo pipefail

SFML_TAG=3.0.2
SFML_COMMIT=0fa201c969e48ecc253581c5841ce73f44d42f49
export DEBIAN_FRONTEND=noninteractive
[ "$(id -u)" = 0 ] && SUDO="" || SUDO="sudo -E"

PACKAGES=(
    g++ make cmake git ca-certificates pkg-config python3
    libgl-dev libglew-dev libglm-dev nlohmann-json3-dev zlib1g-dev
    # For building SFML
    libx11-dev libxrandr-dev libxcursor-dev libxi-dev libudev-dev
    libfreetype-dev libflac-dev libvorbis-dev libogg-dev
    # For the engine tests without a screen or graphics card
    xvfb xauth libgl1-mesa-dri libglx-mesa0 mesa-utils
)
MISSING=()
for p in "${PACKAGES[@]}"; do
    dpkg-query -W -f='${Status}' "$p" 2>/dev/null | grep -q "ok installed" || MISSING+=("$p")
done
if [ ${#MISSING[@]} -gt 0 ]; then
    $SUDO apt-get update || echo "Some package lists failed to update; going on"
    $SUDO apt-get install -y --no-install-recommends "${MISSING[@]}"
fi

# Ubuntu has no SFML 3, so build it into /usr/local, where the Makefile looks
export PKG_CONFIG_PATH=/usr/local/lib/pkgconfig
if ! pkg-config --exact-version="$SFML_TAG" sfml-graphics sfml-window sfml-system sfml-audio; then
    WORK=$(mktemp -d)
    trap 'rm -rf "$WORK"' EXIT
    git clone --quiet --depth 1 --branch "$SFML_TAG" https://github.com/SFML/SFML.git "$WORK/SFML"
    [ "$(git -C "$WORK/SFML" rev-parse HEAD)" = "$SFML_COMMIT" ] || { echo "Unexpected SFML commit"; exit 1; }
    cmake -S "$WORK/SFML" -B "$WORK/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local \
        -DBUILD_SHARED_LIBS=ON -DSFML_BUILD_NETWORK=OFF -DSFML_INSTALL_PKGCONFIG_FILES=ON
    cmake --build "$WORK/build" -j"$(nproc)"
    $SUDO cmake --install "$WORK/build"
fi
$SUDO ldconfig
echo "Ready: $(g++ --version | head -1), SFML $SFML_TAG"
