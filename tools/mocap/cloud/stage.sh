#!/bin/bash
# Run one RGBMoCap worker stage on the cloud CPU venv.
cd /opt/rgb
export RGB_MOCAP_DATA=/opt/rgb RGB_CPU_SHIM=1 RGB_MOCAP_MANAGED=0 PYTHONUNBUFFERED=1 PYTHONUTF8=1 \
  RGB_MOCAP_COMPUTE_MODE=auto RGB_MOCAP_RESOURCE_SAFETY=1 RGB_MOCAP_FLOW_INTERVAL=-1 RGB_MOCAP_FLOW_FAST_SAM=1 \
  RGB_MOCAP_FLOW_BATCH4=1 RGB_MOCAP_FLOW_GPU_CROP=1 RGB_MOCAP_FLOW_HAND_STRIDE4=1 RGB_MOCAP_FLOW_HAMER=0 \
  HF_HOME=/opt/rgb/cache/hf TORCH_HOME=/opt/rgb/cache/torch XDG_CACHE_HOME=/opt/rgb/cache \
  RGB_MOCAP_EXMR_OPTIONS='{"static_camera": true, "smoothing": "global"}'
export RGBMOCAP_BLENDER=/opt/blender45/blender
exec /opt/rgbenv/bin/python -X utf8 -m mocap.worker_progress "$@"
