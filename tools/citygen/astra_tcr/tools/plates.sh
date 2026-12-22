#!/bin/bash
# Resume after any host interruption at the first unfinished view.
set -eu
bash tools/inspect.sh
bash tools/final.sh
python tools/sheet_inspection.py
