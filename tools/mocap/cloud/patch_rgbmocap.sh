#!/bin/bash
# Patches a copy of RGBMoCap (C:\Tools\RGBMoCap code + models, unpacked at /opt/rgb) so FlowHMR runs on a Linux CPU box.
# Together with rgbcpu_shim.py (installed into the venv's site-packages with a .pth, active when RGB_CPU_SHIM=1).
# Already applied inside the kit in project files (Mocap/cloudkit/kit.tar.part*); kept here so the kit can be rebuilt.
set -e
R=${1:-/opt/rgb}; cd $R
F="mocap/flow_*.py mocap/gpu_offload.py third_party/FlowHMR/flowhmr/utils/runtime_*.py third_party/FlowHMR/flowhmr/pipeline/*.py"
# Tensors and models on the CPU.
sed -i -E "s/torch\.device\((['\"])cuda(:0)?(['\"])\)/torch.device('cpu')/g; s/recursive_to\(batch, 'cuda'\)/recursive_to(batch, 'cpu')/; s/device='cuda'/device='cpu'/g; s/device: str = \"cuda\"/device: str = \"cpu\"/g; s/f\"cuda:\{sam_device_ids\[0\]\}\"/\"cpu\"/" $F
sed -i -E 's/torch\.device\("cuda:0" if torch\.cuda\.is_available\(\) else "cpu"\)/torch.device("cpu")/; s/torch\.device\(f"cuda:\{gpu_id\}"\)/torch.device("cpu")/' third_party/FlowHMR/flowhmr/utils/runtime_*.py
# Windows-only psutil fields.
sed -i 's/\.memory_info()\.peak_wset/.memory_info().rss/g; s/memory_info()\.private/memory_info().rss/g' mocap/*.py
# All cores for the worker (the app keeps two free for its GUI).
grep -q RGB_CPU_SHIM mocap/compute_policy.py || sed -i "s/    return max(1,min(requested,max(1,logical-2)))/    if os.environ.get('RGB_CPU_SHIM')=='1':return logical  # cloud CPU box: all cores are ours\n    return max(1,min(requested,max(1,logical-2)))/" mocap/compute_policy.py
# Motion correction: build the native module for Linux and let the loader find a .so.
sed -i "s/files=list(folder.glob('_motion_correction\*.pyd'))/files=list(folder.glob('_motion_correction*.pyd' if os.name=='nt' else '_motion_correction*.so'))/" mocap/correction.py
cd third_party/KimodoMotionCorrection
/opt/rgbenv/bin/pip install -q pybind11 cmake
rm -rf /tmp/mcb
/opt/rgbenv/bin/cmake -S . -B /tmp/mcb -DCMAKE_BUILD_TYPE=Release -Dpybind11_DIR=$(/opt/rgbenv/bin/python -m pybind11 --cmakedir) \
  -DPython3_EXECUTABLE=/usr/bin/python3.11 -DPython_EXECUTABLE=/usr/bin/python3.11 >/tmp/mcb.log
/opt/rgbenv/bin/cmake --build /tmp/mcb -j4 >>/tmp/mcb.log
cp /tmp/mcb/_motion_correction.cpython-311-x86_64-linux-gnu.so bin/
echo PATCHED
