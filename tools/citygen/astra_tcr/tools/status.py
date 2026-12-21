from pathlib import Path
import re
for directory in ('inspection','build/renderlogs'):
 for f in sorted(Path(directory).glob('*.log')):
  s=f.read_text()
  lines=re.findall(r'^([0-9:.]+).*Saved:',s,re.M)
  peak=re.findall('Peak KiB ([0-9]+)',s)
  print(f.stem,' '.join(lines),(str(round(int(peak[0])*1024/1e9,2))+' GB') if peak else s.splitlines()[-1] if s else 'starting')
