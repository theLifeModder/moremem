#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
# trap 'rm -rf "$work"' EXIT
trap 'echo "build dir: $work"' EXIT
version=${GRUB_VERSION:-2.14}
curl -fSL "https://ftp.gnu.org/gnu/grub/grub-$version.tar.xz" -o "$work/grub.tar.xz"
tar -xJf "$work/grub.tar.xz" -C "$work"
cd "$work/grub-$version"
cp "$root/moremem.c" grub-core/commands/
cat "$root/Makefile.core.def.fragment" >> grub-core/Makefile.core.def
./autogen.sh
./configure \
    --with-platform=efi \
    --target=x86_64 \
    --disable-werror \
    --disable-nls \
    TARGET_CC="clang --target=x86_64-unknown-none-elf" \
    TARGET_OBJCOPY=llvm-objcopy \
    TARGET_STRIP=llvm-strip \
    TARGET_NM=llvm-nm \
    TARGET_RANLIB=llvm-ranlib
make -j2
mkdir -p "$root/dist"
cp grub-core/moremem.mod "$root/dist/"
