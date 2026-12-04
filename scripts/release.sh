#!/usr/bin/env bash
set -euo pipefail

tag=${1:-}
if [[ ! $tag =~ ^v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$ || $# -gt 2 ]]; then
    printf 'Usage: %s vMAJOR.MINOR.PATCH [commit]\n' "$0" >&2
    exit 2
fi

repo=$(git -C "$(dirname -- "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)
commit=$(git -C "$repo" rev-parse --verify --end-of-options "${2:-HEAD}^{commit}")
if git -C "$repo" show-ref --verify --quiet "refs/tags/$tag"; then
    printf 'Tag already exists: %s\n' "$tag" >&2
    exit 1
fi

release_dir=$(mktemp -d "${TMPDIR:-/tmp}/roadmap-release.XXXXXX")
trap 'rm -rf -- "$release_dir"' EXIT
source_dir="$release_dir/source"
build_dir="$release_dir/build"
mkdir "$source_dir"

printf 'Testing %s at %s\n' "$tag" "$commit"
git -C "$repo" archive "$commit" | tar -xf - -C "$source_dir"
cmake -S "$source_dir" -B "$build_dir" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
    -DCMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE="$build_dir/bin"
cmake --build "$build_dir" --config Release --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"

version=$("$build_dir/bin/roadmap-workbench" --version)
if [[ $tag != "v$version" ]]; then
    printf 'Requested tag %s differs from the application version %s\n' "$tag" "$version" >&2
    exit 1
fi

ctest --test-dir "$build_dir" --build-config Release --no-tests=error --output-on-failure
git -C "$repo" tag -a "$tag" "$commit" -m "Release $tag"
printf 'Created local tag %s at %s\n' "$tag" "$commit"
