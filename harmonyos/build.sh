#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_dir="$(dirname -- "$project_dir")"
mode="${1:-debug}"
case "$mode" in
  debug|release|--assets-only) ;;
  *) printf 'Usage: bash harmonyos/build.sh [debug|release|--assets-only]\n' >&2; exit 2 ;;
esac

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

raw_dir="$project_dir/entry/src/main/resources/rawfile"
mkdir -p "$raw_dir"
"${PYTHON:-python}" "$repo_dir/tools/assets/pack.py" --source "$repo_dir/assets/v1" \
  --output "$raw_dir/resources.rpak" --package dynamix \
  --package dynamix.wave-test --package dynamix.extra

if [[ "$mode" == --assets-only ]]; then
  exit 0
fi

cd "$project_dir"
"$ohpm" install --all
"$hvigor" --no-daemon -p product=default -p "buildMode=$mode" assembleHap
