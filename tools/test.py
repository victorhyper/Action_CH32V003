#!/usr/bin/env python3
"""Cross-platform native register-model tests; optional LLVM coverage."""
from pathlib import Path
import argparse, json, os, shutil, subprocess
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'output/tests';OUT.mkdir(parents=True,exist_ok=True)
SRC=ROOT/'firmware/ActionNode'
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--coverage',action='store_true',help='also run LLVM coverage and enforce 80% line/branch floor')
args=p.parse_args()
compiler=os.environ.get('CXX') or shutil.which('clang++') or shutil.which('g++')
if not compiler: raise SystemExit('Install clang++ or g++, or set CXX')
san=os.environ.get('SANITIZERS','address,undefined')
flags=['-std=c++14','-Wall','-Wextra','-Werror','-g',f'-fsanitize={san}','-fno-sanitize-recover=all']
prof=[];cov=[]
if args.coverage:
 if 'clang' not in Path(compiler).name: raise SystemExit('--coverage requires clang++; set CXX')
 for name,target in [('llvm-profdata',prof),('llvm-cov',cov)]:
  exe=shutil.which(name)
  if exe:target.append(exe)
  elif shutil.which('xcrun'): target.extend(['xcrun',name])
  else:raise SystemExit(f'--coverage requires {name}')
 flags+=['-fprofile-instr-generate','-fcoverage-mapping']
binary=OUT/('all-tests.exe' if os.name=='nt' else 'all-tests')
sources=[str(ROOT/'tests'/name) for name in ('main.cpp','test_controller.cpp','test_transport.cpp','test_hardware.cpp','test_diagnostics.cpp')]
subprocess.run([compiler,*flags,'-I'+str(SRC),'-I'+str(ROOT/'tests/fakes'),*sources,str(SRC/'controller.cpp'),str(SRC/'diagnostics.cpp'),'-o',str(binary)],check=True)
profile=OUT/'all.profraw'
subprocess.run([str(binary)],env={**os.environ,'LLVM_PROFILE_FILE':str(profile)},check=True)
if args.coverage:
 merged=OUT/'coverage.profdata';subprocess.run([*prof,'merge','-sparse',str(profile),'-o',str(merged)],check=True)
 data=json.loads(subprocess.check_output([*cov,'export',str(binary),'-instr-profile='+str(merged)]))
 rows=[]
 for file in data['data'][0]['files']:
  if '/firmware/ActionNode/' in file['filename'].replace('\\','/'):
   summary=file['summary'];rows.append({'file':Path(file['filename']).name,'lines':summary['lines'],'branches':summary['branches']})
 (OUT/'coverage.json').write_text(json.dumps(rows,indent=2))
 assert rows and all(r['lines']['percent']>=80 and (r['branches']['count']==0 or r['branches']['percent']>=80) for r in rows), 'Firmware line/branch coverage below 80%'
