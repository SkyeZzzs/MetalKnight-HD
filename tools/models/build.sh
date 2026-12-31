#!/bin/bash
# 重新生成机甲部件模型 → assets/m。需要 Blender 4（BLENDER=路径）
# 用法：build.sh [legs|bodies|weapons] [编号…]，不带参数 = 全部
set -e
cd "$(dirname "$0")"
B=${BLENDER:-blender}
make() {
    f=$1
    shift
    [ $# -gt 0 ] || set -- $(grep -oE "[0-9]{4,5} ?: ?[a-z]" "$f.py" | grep -oE "[0-9]+" | sort -u)
    "$B" -b --python "$f.py" -- "$@" | grep -E "^model|Error|error"
}
if [ $# -gt 0 ]; then make "$@"; else for f in legs bodies weapons; do make $f; done; fi
