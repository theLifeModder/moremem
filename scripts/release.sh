#!/usr/bin/env bash
set -euo pipefail
version=$1
name="moremem-v-$version-devonly"
zip -j "$name.zip" dist/moremem.mod README.md moremem.c Makefile.core.def.fragment
if gh release view "$name" >/dev/null 2>&1; then
  echo "Release already exists: $name" >&2; exit 1
fi
gh release create "$name" "$name.zip" --target "$GITHUB_SHA" --title "$name" --prerelease --notes 'Experimental developer-only build. Requires matching GRUB ABI; not hardware validated.'
