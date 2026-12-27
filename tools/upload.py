#!/usr/bin/env python3
"""Program/verify first, then enable WCH-Link SDI in a separate process."""
import argparse
import re
import subprocess
import sys
from pathlib import Path

def run_stage(args):
    result=subprocess.run(args,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    print(result.stdout or '',end='',flush=True)
    return result

def upload(openocd,config,elf):
    # Tcl brace quoting is safe for the normal Arduino build path; reject paths
    # containing brace/newline characters instead of interpreting extra commands.
    if any(c in elf for c in '{}\r\n'):
        print('Unsupported brace/newline in firmware path',file=sys.stderr)
        return 2
    flash=run_stage([openocd,'-f',config,'-c','init','-c','halt','-c',
                     'program {'+elf+'} verify; wlink_reset_resume; exit;'])
    if flash.returncode:
        return flash.returncode if flash.returncode>0 else 1
    print('Firmware upload completed. Enabling SDI logging separately...',flush=True)
    sdi=run_stage([openocd,'-f',config,'-c','sdi_printf 1','-c','init','-c','shutdown'])
    # This vendor build deliberately calls exit(1) after applying the setting.
    # Never apply this exception to the flash process or to an unrelated error.
    enabled=re.search(r'^Info\s*:\s*SDI_PRINTF\s+ENABLE\s*$',sdi.stdout or '',re.MULTILINE)
    if sdi.returncode in (0,1) and enabled:
        print('SDI logging enabled. Open the WCH-LinkE serial port.',flush=True)
    else:
        print('WARNING: Firmware was uploaded, but SDI enable was not confirmed '
              f'(exit {sdi.returncode}). See the output above.',flush=True)
    return 0

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--openocd',required=True);parser.add_argument('--config',required=True);parser.add_argument('--elf',required=True)
    args=parser.parse_args()
    if not Path(args.elf).is_file():parser.error('firmware ELF does not exist')
    try:sys.exit(upload(args.openocd,args.config,args.elf))
    except OSError as error:parser.exit(2,str(error)+'\n')
