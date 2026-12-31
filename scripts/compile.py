#!/usr/bin/python3
"""Compile the current firmware without flashing; all build state is ignored."""
from pathlib import Path
import subprocess,shutil,os
from project import ROOT,WORK,SOURCE,DATA,REPORTS,esphome
REPORTS.mkdir(parents=True,exist_ok=True);WORK.mkdir(exist_ok=True)
exe=esphome();v=subprocess.run([exe,'version'],text=True,capture_output=True,check=True)
assert '2026.10.1' in v.stdout+v.stderr,'Install the exact ESPHome pin in firmware/requirements.txt'
if SOURCE.exists():shutil.rmtree(SOURCE)
shutil.copytree(ROOT/'firmware',SOURCE,ignore=shutil.ignore_patterns('__pycache__','.esphome','secrets.yaml'))
subprocess.run([os.sys.executable,ROOT/"scripts/build-portal.py","--check"],check=True)
env=dict(os.environ,ESPHOME_DATA_DIR=str(DATA),VOLTMETER_GIT_REVISION=subprocess.check_output(["git","describe","--tags","--always","--dirty"],cwd=ROOT,text=True).strip());env.setdefault('XDG_CACHE_HOME',str(WORK/'cache'));env.setdefault('PLATFORMIO_CORE_DIR',str(WORK/'platformio'))
with (REPORTS/'firmware-compile.log').open('w') as log:
 subprocess.run([exe,'compile',SOURCE/'voltmeter.yaml'],env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
print('PASS pinned firmware compile; no device flashed. Log: docs/verification/firmware-compile.log')
