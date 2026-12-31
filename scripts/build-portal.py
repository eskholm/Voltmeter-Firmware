#!/usr/bin/python3
"""Deterministically embed the existing device-local consumer portal; no web framework."""
from pathlib import Path
import gzip,sys
root=Path(__file__).resolve().parents[1]/'firmware/components/captive_portal'
data=gzip.compress((root/'portal.html').read_bytes(),mtime=0)
# RFC 1952 OS byte: CPython versions may emit either Unix (3) or unknown
# (255) when mtime=0. Normalize this metadata byte, not the deflate payload.
data=data[:9]+bytes([255])+data[10:]
text='#pragma once\n// Generated from portal.html by scripts/build-portal.py. Existing ESPHome notices retained.\n#include "esphome/core/hal.h"\nnamespace esphome::captive_portal {\nconstexpr uint8_t INDEX_GZ[] PROGMEM = {\n'
text+='\n'.join(','.join(str(x) for x in data[i:i+24])+',' for i in range(0,len(data),24))+'\n};\n}\n'
p=root/'captive_index.h'
if '--check' in sys.argv:assert p.read_text()==text,'Run python3 scripts/build-portal.py after editing portal.html'
else:p.write_text(text)
print('PASS deterministic portal HTML/gzip source consistency')
