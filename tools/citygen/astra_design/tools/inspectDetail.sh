#!/bin/bash
set -eu
blender -b -P tools/render.py -- C3_street three 600 3 inspection/C3_street >inspection/C3_street.log 2>&1
