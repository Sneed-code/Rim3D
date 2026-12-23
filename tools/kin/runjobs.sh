while read -r k l; do export KIN=$k; n=${l%% *}; python3 body.py $l 2>&1 | grep -E "Error"; DN=1 bash br.sh $n; rm -f ${n}_s.npz; done < jobs.txt; touch alldone
