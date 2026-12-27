#!/usr/bin/env python3
"""Native state-machine/transport/register-model tests, sanitizers and coverage."""
from pathlib import Path
import os,subprocess,json
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'output/tests';OUT.mkdir(parents=True,exist_ok=True)
SRC=ROOT/'firmware/ActionNode'
binary=OUT/'all-tests';profile=OUT/'all.profraw'
subprocess.run(['clang++','-std=c++14','-Wall','-Wextra','-Werror','-g','-fprofile-instr-generate','-fcoverage-mapping','-fsanitize=address,undefined','-I'+str(SRC),'-I'+str(ROOT/'tests/fakes'),*[str(ROOT/'tests'/name) for name in ('main.cpp','test_controller.cpp','test_transport.cpp','test_hardware.cpp','test_diagnostics.cpp')],str(SRC/'controller.cpp'),str(SRC/'diagnostics.cpp'),'-o',str(binary)],check=True)
subprocess.run([str(binary)],env={**os.environ,'LLVM_PROFILE_FILE':str(profile)},check=True)
merged=OUT/'coverage.profdata'
subprocess.run(['xcrun','llvm-profdata','merge','-sparse',str(profile),'-o',str(merged)],check=True)
args=['xcrun','llvm-cov','export',str(binary),'-instr-profile='+str(merged)]
coverage=json.loads(subprocess.check_output(args))
rows=[]
for file in coverage['data'][0]['files']:
    if '/firmware/ActionNode/' in file['filename']:
        summary=file['summary'];row={'file':Path(file['filename']).name,'lines':summary['lines'],'branches':summary['branches']};rows.append(row)
        print(row)
(OUT/'coverage.json').write_text(json.dumps(rows,indent=2))
assert all(r['lines']['percent']>=80 and (r['branches']['count']==0 or r['branches']['percent']>=80) for r in rows), 'Firmware line/branch coverage below 80%'
