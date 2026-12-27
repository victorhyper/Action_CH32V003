#!/usr/bin/env python3
"""Compile both exact CH32V003F4 nodes with WCH 1.0.4; never upload."""
import hashlib, json, os, shutil, subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
CORE='WCH:ch32v';VERSION='1.0.4'
FQBN='WCH:ch32v:CH32V00x_EVT:pnum=CH32V003F4'
mac=Path('/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli')
CLI=os.environ.get('ARDUINO_CLI') or shutil.which('arduino-cli') or (str(mac) if mac.is_file() else None)
if not CLI:raise SystemExit('Install Arduino CLI or set ARDUINO_CLI')
config=Path(os.environ.get('ARDUINO_CLI_CONFIG',str(Path.home()/'.arduinoIDE/arduino-cli.yaml')))
base=[CLI]+(['--config-file',str(config)] if config.is_file() else [])
rows=subprocess.check_output([*base,'core','list'],text=True).splitlines()
if not any(line.split()[:2]==[CORE,VERSION] for line in rows):
 raise SystemExit(f'Install exactly {CORE}@{VERSION} before building')
profiles=[]
for node in (1,2):
 output=ROOT/'output'/('node_A' if node==1 else 'node_B')
 output.mkdir(parents=True,exist_ok=True)
 flags=f'-DACTION_HSI_CLOCK=1 -DACTION_NODE_ID={node}'
 subprocess.run([*base,'compile','--fqbn',FQBN,'--build-path',str(output/'build'),'--output-dir',str(output),'--build-property','compiler.c.extra_flags=-DSYSCLK_FREQ_48MHZ_HSI=48000000','--build-property','build.extra_flags='+flags,str(ROOT/'firmware/ActionNode')],check=True)
 profile={'node_id':node,'address_7bit':hex(0x30+node),'fqbn':FQBN,'core':CORE+'@'+VERSION,'flags':flags,'artifacts':{}}
 for name in ('ActionNode.ino.bin','ActionNode.ino.hex','ActionNode.ino.elf'):
  f=output/name
  if not f.is_file():raise SystemExit(f'Missing artifact: {name}')
  profile['artifacts'][name]={'bytes':f.stat().st_size,'sha256':hashlib.sha256(f.read_bytes()).hexdigest()}
 (output/'profile.json').write_text(json.dumps(profile,indent=2)+'\n');profiles.append(profile)
assert profiles[0]['artifacts']['ActionNode.ino.bin']['sha256']!=profiles[1]['artifacts']['ActionNode.ino.bin']['sha256'],'A and B must not have identical firmware'
