#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${MODEL_VENV:?Set MODEL_VENV to a dedicated Python 3.11 venv}"
mkdir -p build/models
cache="$PWD/build/models"
fetch() {
    if [[ ! -f "$cache/$1" ]]; then
        curl -fsSL --proto '=https' --retry 3 --max-time 300 "$2" -o "$cache/$1.part"
        mv "$cache/$1.part" "$cache/$1"
    fi
    echo "$3  $cache/$1" | sha256sum -c -
}
fetch yolov8n-oiv7.pt https://github.com/ultralytics/assets/releases/download/v8.3.0/yolov8n-oiv7.pt \
    3851dfbf39ed2a076b1f39215cc22dba64eb5646f282bf964703785b0bed6a41
fetch MDV6-yolov10-c.pt https://zenodo.org/api/records/15398270/files/MDV6-yolov10-c.pt/content \
    21ee78a2d4887128e2a4920937d3295b493f44d788d13e1a635378c16dd74ef7
fetch yolo11s.pt https://github.com/ultralytics/assets/releases/download/v8.3.0/yolo11s.pt \
    85a76fe86dd8afe384648546b56a7a78580c7cb7b404fc595f97969322d502d5
python="$(readlink -f "$MODEL_VENV/bin/python")"
bwrap --unshare-all --die-with-parent --new-session --clearenv \
    --ro-bind /usr /usr --ro-bind /lib /lib --ro-bind /lib64 /lib64 --symlink usr/bin /bin \
    --ro-bind "$(dirname "$(dirname "$python")")" /python --ro-bind "$MODEL_VENV" /venv \
    --ro-bind "$PWD/setup/convert-models.py" /convert.py \
    --bind "$cache" /models --chdir /models --tmpfs /tmp --dev /dev --proc /proc \
    --setenv PATH /python/bin:/usr/bin --setenv HOME /tmp --setenv PYTHONDONTWRITEBYTECODE 1 \
    --setenv PYTHONPATH /venv/lib/python3.11/site-packages --setenv OMP_NUM_THREADS 2 \
    /python/bin/python3.11 /convert.py
for model in oiv7 mdv6 yolo11s; do
    cp "$cache/${model}_416.ncnn."{param,bin} models/
done
(cd models && sha256sum -c ../setup/models.sha256)
