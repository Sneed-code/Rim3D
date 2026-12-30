#!/bin/bash
# swatches.sh out.jpg NAME ...: swatch.py, four at a time
out=$1; shift; T=$(mktemp -d); i=0; n=$(( ($#+3)/4 )); a=("$@"); cd "$(dirname "$0")"
for ((j=0;j<$#;j+=n)); do TH=1 python3 swatch.py $T/$i.jpg ${a[@]:j:n} > $T/$i.log 2>&1 & i=$((i+1)); done; wait
python3 - $out "$@" <<'P'
import sys,os; from PIL import Image,ImageDraw
M=sys.argv[2:]; D=os.environ.get('OUT','/home/user/astra/dock')+'/work_gate/sw_%s.jpg'; S=Image.open(D%M[0]).size[0]; w=min(int(os.environ.get('COLS','5')),len(M)); h=-(-len(M)//w); I=Image.new('RGB',(w*S,h*(S+20)),(20,20,20)); d=ImageDraw.Draw(I)
for i,m in enumerate(M): I.paste(Image.open(D%m),(i%w*S,i//w*(S+20)+20)); d.text((i%w*S+6,i//w*(S+20)+4),m,fill=(255,255,255))
I.save(sys.argv[1],quality=92)
P
