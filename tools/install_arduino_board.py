#!/usr/bin/env python3
"""Add a project-specific Arduino board profile without editing vendor files."""
from pathlib import Path
import shutil
ROOT=Path(__file__).resolve().parents[1]
CORE=Path.home()/'Library/Arduino15/packages/WCH/hardware/ch32v/1.0.4'
source=(CORE/'boards.txt').read_text()
base='CH32V00x_EVT.'
lines=['# BEGIN ACTION11 MANAGED','menu.actionnode=Action Node']
for line in source.splitlines():
    if line.startswith(base):
        key,value=line[len(base):].split('=',1)
        if key=='name':value='Action 1.1 CH32V003 (internal 48MHz)'
        if key=='build.extra_flags':continue
        lines.append('action11.'+key+'='+value)
lines.extend([
'action11.compiler.c.extra_flags=-DSYSCLK_FREQ_48MHZ_HSI=48000000',
'action11.menu.actionnode.A=CH32_A / M1-M2 / Servo1-2 / 0x31',
'action11.menu.actionnode.A.build.extra_flags=-DACTION_HSI_CLOCK=1 -DACTION_NODE_ID=1',
'action11.menu.actionnode.B=CH32_B / M3-M4 / Servo3-4 / 0x32',
'action11.menu.actionnode.B.build.extra_flags=-DACTION_HSI_CLOCK=1 -DACTION_NODE_ID=2',
f'action11.tools.WCH_linkE.upload.pattern="/usr/bin/python3" "{ROOT / "tools/upload.py"}" --openocd "{{path}}{{cmd}}" --config "{{upload.config}}" --elf "{{build.path}}/{{build.project_name}}.elf"',
'# END ACTION11 MANAGED'])
path=CORE/'boards.local.txt'
old=path.read_text() if path.exists() else ''
start='# BEGIN ACTION11 MANAGED';end='# END ACTION11 MANAGED'
if (start in old)!=(end in old):raise RuntimeError('Incomplete managed section; refusing to overwrite')
if start in old:
    a=old.index(start);b=old.index(end,a)+len(end);old=old[:a]+old[b:]
if path.exists():
    backup=path.with_suffix('.txt.before-action11')
    if not backup.exists():shutil.copy2(path,backup)
path.write_text(old.rstrip()+'\n\n'+'\n'.join(lines)+'\n')
(ROOT/'docs/arduino-board-profile.txt').write_text('\n'.join(lines)+'\n')
print(path)
