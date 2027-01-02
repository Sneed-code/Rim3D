cd /home/user/drac; . ./env.sh
one(){ [ "$2" = n ] && python3 neck.py $1 >w/n$1 2>&1; python3 - $1 <<'P' >w/l$1 2>&1
import sys,pickle; sys.argv=['figure.py',sys.argv[1]]; import figure
F=figure.make(sys.argv[1],levels=3); pickle.dump({k:v for k,v in F.items() if k not in('Bd','G')},open(f'w/F_{sys.argv[1]}.pkl','wb'))
P
python3 heads.py $1; python3 beside.py $1; grep -h Error w/l$1; }
one m $1 & one f $1 & wait
