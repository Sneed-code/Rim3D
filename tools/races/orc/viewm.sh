cd /home/user/orc; export SEX=m; (for n in $1 $2; do python3 show4.py $n >/tmp/v_$n.log 2>&1 & done; wait)
