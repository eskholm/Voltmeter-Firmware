#!/usr/bin/python3
"""Compile and execute production settings, policy and runtime against controlled IO."""
from pathlib import Path
import subprocess,tempfile
r=Path(__file__).resolve().parents[1];o=r/'docs/verification';o.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory() as td:
 binary=Path(td)/'consumer'
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I'+str(r/'tests/consumer_support'),'-I'+str(r/'tests/support'),'-I'+str(r/'tests/native_support'),'-I'+str(r/'firmware'),str(r/'tests/test_consumer.cpp'),'-o',str(binary)],check=True)
 result=subprocess.run([binary],capture_output=True,text=True);(o/'consumer-host-tests.txt').write_text(result.stdout+result.stderr);assert result.returncode==0,(result.returncode,result.stdout,result.stderr);print(result.stdout)
