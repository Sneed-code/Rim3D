#!/bin/bash
# One-command setup of the cloud CPU mocap kit (thread sqqub6). Run as root: bash setup.sh
set -e
K=/mnt/project-files/Mocap/cloudkit
echo "[1/6] unpack kit (~5 GB)"; mkdir -p /opt && cd /opt && cat $K/kit.tar.part* | tar -xf -
echo "[2/6] system libs"; (apt-get install -y libegl1 libgl1-mesa-dri libegl-mesa0 >/tmp/apt.log 2>&1 || (apt-get update >/dev/null 2>&1 && apt-get install -y libegl1 libgl1-mesa-dri libegl-mesa0 >/tmp/apt.log 2>&1))
command -v uv >/dev/null || pip install uv
echo "[3/6] python env"; uv venv -q -p 3.11 /opt/rgbenv
VIRTUAL_ENV=/opt/rgbenv uv pip install -q pip setuptools wheel numpy==1.26.4
VIRTUAL_ENV=/opt/rgbenv uv pip install -q --no-build-isolation chumpy==0.70
grep -v -i '^chumpy' $K/rgbenv-lock.txt > /tmp/lock.txt; VIRTUAL_ENV=/opt/rgbenv uv pip install -q -r /tmp/lock.txt
SP=$(/opt/rgbenv/bin/python -c "import site;print(site.getsitepackages()[0])")
cp $K/rgbcpu_shim.py $SP/; echo "import rgbcpu_shim" > $SP/rgbcpu_shim.pth
echo "[4/6] blender 4.5 (bpy)"; uv venv -q -p 3.11 /opt/bpy45; VIRTUAL_ENV=/opt/bpy45 uv pip install -q "bpy>=4.5,<4.6"
mkdir -p /opt/blender45 && cp $K/blender45_wrapper /opt/blender45/blender && chmod +x /opt/blender45/blender
echo "[5/6] model receipts"; cd /opt/rgb/models && /opt/rgbenv/bin/python - <<'PY'
import json, os, pathlib
for r in pathlib.Path('.').rglob('*.receipt.json'):
    f = pathlib.Path(str(r)[:-len('.receipt.json')])
    if f.is_file():
        st = json.loads(r.read_text())['stat']; os.utime(f, ns=(st[1], st[1]))
PY
cp $K/scripts/* /opt/mocapcloud/ && chmod +x /opt/mocapcloud/stage.sh
/opt/rgbenv/bin/yolo settings sync=False >/dev/null 2>&1 || true
echo "[6/6] check"; RGB_CPU_SHIM=1 /opt/rgbenv/bin/python -c "import torch, ultralytics; print('torch', torch.__version__, 'ok')"; /opt/blender45/blender --version
mkdir -p /opt/mc/clips /opt/mc/out /opt/mc/proj /opt/mc/checks
echo SETUP_DONE
