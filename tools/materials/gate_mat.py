"""gate_mat.py: kept for older scripts (gate.py, enrich.py); the check itself is sheets.py."""
from sheet_check import TILE,bands as one,seen,limits,CAT
import os; R=os.environ.get('OUT') or os.getcwd(); SMOOTH=[k for k in CAT if limits(k)[0]<.04]
