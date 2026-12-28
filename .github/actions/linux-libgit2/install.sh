#!/usr/bin/env bash
# Rebuild Ubuntu 24.04's libgit2 with ssh-time-limit.patch, and install it over the original.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
work="$(mktemp -d)"
export DEBIAN_FRONTEND=noninteractive

sudo tee /etc/apt/sources.list.d/holder-libgit2-source.sources >/dev/null <<'SOURCES'
Types: deb-src
URIs: http://archive.ubuntu.com/ubuntu/
Suites: noble noble-updates noble-security
Components: main universe
Signed-By: /usr/share/keyrings/ubuntu-archive-keyring.gpg
SOURCES
sudo apt-get update
sudo apt-get install -y --no-install-recommends dpkg-dev
sudo apt-get build-dep -y --no-install-recommends libgit2

cd "${work}"
# The source includes Ubuntu's own security patches.
apt-get source libgit2
cd libgit2-*/
patch -p1 < "${here}/ssh-time-limit.patch"
DEB_BUILD_OPTIONS="nocheck parallel=$(nproc)" dpkg-buildpackage -b -us -uc
sudo dpkg -i "${work}"/libgit2-1.7_*.deb "${work}"/libgit2-dev_*.deb

timeout 30 python3 "${here}/check-ssh-limit.py" libgit2.so.1.7
