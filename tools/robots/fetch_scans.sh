#!/bin/bash
# fetch ambientCG 2K JPG sets (CC0)
for a in "$@"; do d=/home/user/work/tex/$a; [ -d $d ] && continue; mkdir -p $d; curl -sL --max-time 120 -o /tmp/$a.zip "https://ambientcg.com/get?file=${a}_2K-JPG.zip" && unzip -qo /tmp/$a.zip -d $d; ls $d | wc -l; rm -f /tmp/$a.zip; done
