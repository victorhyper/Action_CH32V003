#!/usr/bin/env python3
"""Build both nodes without changing the installed WCH core or the sketch."""
import os
from pathlib import Path
import shutil
import subprocess
ROOT=Path(__file__).resolve().parents[1]
CLI=os.environ.get('ARDUINO_CLI') or shutil.which('arduino-cli') or '/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli'
CONFIG=Path.home()/'.arduinoIDE/arduino-cli.yaml'
for node in (1,2):
    output=ROOT/'output'/('node_A' if node==1 else 'node_B')
    output.mkdir(parents=True,exist_ok=True)
    args=[CLI,'compile','--fqbn','WCH:ch32v:CH32V00x_EVT','--build-path',str(output/'build'),'--output-dir',str(output),'--build-property','compiler.c.extra_flags=-DSYSCLK_FREQ_48MHZ_HSI=48000000','--build-property',f'build.extra_flags=-DACTION_HSI_CLOCK=1 -DACTION_NODE_ID={node}',str(ROOT/'firmware/ActionNode')]
    if CONFIG.exists():args[2:2]=['--config-file',str(CONFIG)]
    subprocess.run(args,check=True)
