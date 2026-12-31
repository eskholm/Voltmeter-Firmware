#!/usr/bin/python3
"""Independent production-runtime scenarios with actual sleep/reboot boundaries."""
from pathlib import Path
import subprocess,tempfile
r=Path(__file__).resolve().parents[1];o=r/'docs/verification';o.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory() as td:
 for name,source in [('consumer-extended','test_consumer_extended.cpp'),('ha-pairing','test_ha_pairing.cpp'),('activity','test_activity.cpp'),('vm-ble','test_vm_ble.cpp')]:
  binary=Path(td)/name
  subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I'+str(r/'tests/consumer_support'),'-I'+str(r/'tests/support'),'-I'+str(r/'tests/native_support'),'-I'+str(r/'firmware'),str(r/'tests'/source),'-o',str(binary)],check=True)
  result=subprocess.run([binary],capture_output=True,text=True)
  (o/f'{name}-host-tests.txt').write_text(result.stdout+result.stderr)
  assert result.returncode==0,(result.returncode,result.stdout,result.stderr)
  print(result.stdout)
