#!/bin/bash
# 预拍逻辑（PreBuffer / MotionTrigger）的离线测试，只需要 JDK
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
SRC="$ROOT/android/src/main/java/app/alphafocus"
javac -encoding UTF-8 -d "$OUT" "$SRC/PreBuffer.java" "$SRC/MotionTrigger.java" "$ROOT/tests/java/PreCaptureTest.java"
java -Dstdout.encoding=UTF-8 -Dfile.encoding=UTF-8 -cp "$OUT" app.alphafocus.PreCaptureTest
