while read -r l; do [ -n "$l" ] && (python3 body.py $l 2>&1 | grep -E "Error|line" ) & done; wait
