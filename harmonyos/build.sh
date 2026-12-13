#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_dir="$(dirname -- "$project_dir")"
mode="${1:-debug}"
case "$mode" in
  debug|release|--assets-only) ;;
  *) printf 'Usage: bash harmonyos/build.sh [debug|release|--assets-only]\n' >&2; exit 2 ;;
esac

case "${RDNX_WITH_ASSETS:-ON}" in
  ON) product=default ;;
  OFF) product=noAssets ;;
  *) printf 'RDNX_WITH_ASSETS must be ON or OFF\n' >&2; exit 2 ;;
esac
if [[ "$product" == noAssets && "$mode" == --assets-only ]]; then
  printf 'Cannot use --assets-only with RDNX_WITH_ASSETS=OFF\n' >&2
  exit 2
fi

if [[ "$mode" != --assets-only ]]; then
  program_files="${PROGRAMFILES:-${ProgramFiles:-C:/Program Files}}"
  studio="$(cygpath -au "${DEVECO_STUDIO_HOME:-$program_files/Huawei/DevEco Studio}")"
  ohpm="$studio/tools/ohpm/bin/ohpm.bat"
  hvigor="$studio/tools/hvigor/bin/hvigorw.bat"
  if [[ ! -f "$ohpm" || ! -f "$hvigor" ]]; then
    printf 'DevEco Studio tools were not found under %s\n' "$studio" >&2
    exit 1
  fi
  export DEVECO_SDK_HOME="$(cygpath -aw "$studio/sdk")"
  export JAVA_HOME="$(cygpath -aw "$studio/jbr")"
  export PATH="$studio/tools/node:$PATH"
fi

if [[ "$product" == default ]]; then
  raw_dir="$project_dir/entry/src/main/resources/rawfile"
  mkdir -p "$raw_dir"
  "${PYTHON:-python}" "$repo_dir/tools/assets/pack.py" --source "$repo_dir/assets/v1" \
    --output "$raw_dir/resources.rpak" --package dynamix \
    --package dynamix.wave-test --package dynamix.extra
fi

if [[ "$mode" == --assets-only ]]; then
  exit 0
fi

cd "$project_dir"
"$ohpm" install --all
"$hvigor" --no-daemon -p "product=$product" -p "buildMode=$mode" assembleHap
