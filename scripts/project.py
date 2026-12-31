"""Shared locations and Git identity for the single active VoltMeter project."""
from pathlib import Path
import os,shutil,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
WORK=ROOT/'.build'
SOURCE=WORK/'source'
DATA=WORK/'esphome'
BUILD=DATA/'build/voltmeter'
REPORTS=ROOT/'docs/verification'
def git_revision():
 return subprocess.check_output(['git','describe','--tags','--always','--dirty'],cwd=ROOT,text=True).strip()
def esphome():
 candidate=os.environ.get('VOLTMETER_ESPHOME') or (str(ROOT/'.venv/bin/esphome') if (ROOT/'.venv/bin/esphome').exists() else shutil.which('esphome'))
 if not candidate:raise RuntimeError('ESPHome is missing. Install firmware/requirements.txt into .venv; see docs/development.md.')
 return Path(candidate).resolve()
def firmware_python():
 candidate=os.environ.get('VOLTMETER_PYTHON')
 if candidate:return candidate
 exe=esphome();python=exe.parent/'python'
 return str(python) if python.exists() else sys.executable
