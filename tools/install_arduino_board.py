#!/usr/bin/env python3
"""Install the exact Action board profile in the local WCH 1.0.4 core."""
from pathlib import Path
import os, shutil, sys
ROOT=Path(__file__).resolve().parents[1]
if os.environ.get('ARDUINO_DATA_DIR'):
 data=Path(os.environ['ARDUINO_DATA_DIR'])
elif sys.platform=='darwin':data=Path.home()/'Library/Arduino15'
elif os.name=='nt':data=Path(os.environ.get('LOCALAPPDATA',str(Path.home()/'AppData/Local')))/'Arduino15'
else:data=Path.home()/'.arduino15'
CORE=data/'packages/WCH/hardware/ch32v/1.0.4'
if not (CORE/'boards.txt').is_file():raise SystemExit('Install WCH ch32v 1.0.4 or set ARDUINO_DATA_DIR')
source=(CORE/'boards.txt').read_text()
base='CH32V00x_EVT.'
lines=['# BEGIN ACTION11 MANAGED','menu.actionnode=Action Node']
for line in source.splitlines():
 if line.startswith(base):
  key,value=line[len(base):].split('=',1)
  if key.startswith('menu.pnum.') and not (key=='menu.pnum.CH32V003F4' or key.startswith('menu.pnum.CH32V003F4.')):continue
  if key=='name':value='Action 1.1 CH32V003 (internal 48MHz)'
  if key=='build.extra_flags':continue
  lines.append('action11.'+key+'='+value)
lines.extend([
 'action11.compiler.c.extra_flags=-DSYSCLK_FREQ_48MHZ_HSI=48000000',
 'action11.menu.actionnode.A=CH32_A / M1-M2 / Servo1-2 / 0x31',
 'action11.menu.actionnode.A.build.extra_flags=-DACTION_HSI_CLOCK=1 -DACTION_NODE_ID=1',
 'action11.menu.actionnode.B=CH32_B / M3-M4 / Servo3-4 / 0x32',
 'action11.menu.actionnode.B.build.extra_flags=-DACTION_HSI_CLOCK=1 -DACTION_NODE_ID=2',
 f'action11.tools.WCH_linkE.upload.pattern="{sys.executable}" "{ROOT / "tools/upload.py"}" --openocd "{{path}}{{cmd}}" --config "{{upload.config}}" --elf "{{build.path}}/{{build.project_name}}.elf"',
 '# END ACTION11 MANAGED'])
path=CORE/'boards.local.txt'
old=path.read_text() if path.exists() else ''
start='# BEGIN ACTION11 MANAGED';end='# END ACTION11 MANAGED'
if old.count(start)!=old.count(end) or old.count(start)>1:raise RuntimeError('Incomplete or duplicate managed section; refusing to overwrite')
if start in old:
 a=old.index(start);b=old.index(end,a)+len(end);old=old[:a]+old[b:]
if path.exists():
 backup=path.with_suffix('.txt.before-action11')
 if not backup.exists():shutil.copy2(path,backup)
path.write_text(old.rstrip()+'\n\n'+'\n'.join(lines)+'\n')
print(path) # Local absolute paths are not written back to the repository.
