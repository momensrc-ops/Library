#!/bin/sh
# Builds build/arabiclib for the Kindle (armhf) with Docker on a PC (x86 is fine:
# the container is emulated through QEMU; the first run installs qemu support).
set -e
docker run --privileged --rm tonistiigi/binfmt --install arm >/dev/null 2>&1 || true
docker run --rm --platform linux/arm/v7 -v "$PWD":/src -w /src ubuntu:18.04 sh -c '
  apt-get update -qq &&
  DEBIAN_FRONTEND=noninteractive apt-get install -y -qq build-essential pkg-config libgtk2.0-dev binutils >/dev/null &&
  make clean kindle'
ls -la build/arabiclib
