#!/usr/bin/python3
"""Copy the actual native merged build; preserve NVS by validating its partition."""
from pathlib import Path
import json,hashlib,struct,shutil,subprocess,sys
from project import ROOT as R,BUILD,git_revision

# Capture source identity before replacing any existing installer outputs.
# Older checkouts may still track those generated files despite .gitignore.
revision=git_revision()
subprocess.run([sys.executable,R/'scripts/check-firmware.py'],check=True)
defines=(BUILD/'src/esphome/core/defines.h').read_text()
assert '#define ESPHOME_PROJECT_VERSION '+json.dumps(revision) in defines.splitlines(), 'Compiled firmware revision does not match the source checkout'
assert "factory_write_calibration: 'false'" in (R/'firmware/voltmeter.yaml').read_text()
W=R/'web/installer';B=BUILD/'build';image=(B/'firmware.factory.bin').read_bytes();table=(B/'partition_table/partition-table.bin').read_bytes();parts=[]
for i in range(0,len(table),32):
 block=table[i:i+32]
 if block[:2]!=b'\xaa\x50':break
 magic,typ,sub,offset,size,label,flags=struct.unpack('<HBBII16sI',block);parts.append({'label':label.rstrip(b'\0').decode(),'type':typ,'subtype':sub,'offset':offset,'size':size})
nvs=next(p for p in parts if p['label']=='nvs');assert (len(image)+4095)//4096*4096<nvs['offset']==0x390000 and image[0]==0xe9
shutil.copyfile(B/'firmware.factory.bin',W/'VoltMeter.bin')
ota=(B/'firmware.ota.bin').read_bytes()
assert ota==image[0x10000:] and ota[0]==0xe9 and ota[12:14]==bytes([5,0]) and ota[23]==1
assert ota[80:90]==b'voltmeter\0' and all(len(ota)<=next(p['size'] for p in parts if p['label']==label) for label in ('app0','app1'))
(W/'VoltMeter.ota.bin').write_bytes(ota)
source={str(p.relative_to(R/'firmware')):hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted((R/'firmware').rglob('*')) if p.is_file() and p.suffix in ['.h','.cpp','.yaml','.py']}
metadata={'status':'Compiled public prototype recovery image; no physical USB programming test performed. Static HTTPS hosting prepared, not deployed.','git_revision':revision,'ESPHome':'2026.10.1','ESP_IDF':'5.5.6','chip':'ESP32-C3','flash_size':4194304,'image_bytes':len(image),'sha256':hashlib.sha256(image).hexdigest(),'partition_table':parts,'NVS_offset':nvs['offset'],'source_sha256':source,'normal_recovery':'Espressif esptool-js0.7.0, eraseAll=false without user erase option, SHA256 download check, MD5 flash verification callback; NVS lies outside all written sectors.','API_key':'Open LAN API. No key required or served. Existing NVS is preserved.','calibration':'Existing NVS calibration record wins over recovery image default1.0/0.0. No physical unit has been calibrated.'}
metadata['ota_sha256']=hashlib.sha256(ota).hexdigest()
(W/'build.json').write_text(json.dumps(metadata,indent=2)+'\n');(W/'SHA256SUMS.txt').write_text(metadata['sha256']+'  VoltMeter.bin\n'+metadata['ota_sha256']+'  VoltMeter.ota.bin\n')
print('PASS merged compiled ESP32-C3 image',len(image),'bytes; sector-rounded range excludes NVS',hex(nvs['offset']))
