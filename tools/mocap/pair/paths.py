"""Where the pair tools keep their scratch files (PAIR_WORK): clips/, mh/ (MakeHuman data), ph/, fr/, pf.so."""
import os
WORK=os.environ.get("PAIR_WORK","/root/work/pair")
REPO=os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../.."))
