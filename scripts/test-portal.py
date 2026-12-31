#!/usr/bin/python3
"""Actual-source browser logic and route contracts; not physical HTTP/AP validation."""
from pathlib import Path
import subprocess,gzip,re
root=Path(__file__).resolve().parents[1];component=root/'firmware/components/captive_portal';reports=root/'docs/verification';reports.mkdir(exist_ok=True)
subprocess.run(['python3',root/'scripts/build-portal.py','--check'],check=True)
source=(component/'captive_portal.cpp').read_text();header=(component/'captive_portal.h').read_text()
assert 'this->active_ && (request->method() == HTTP_GET || request->method() == HTTP_POST)' in header
assert 'if(!this->active_){req->send(403' in source
assert 'req->method()==HTTP_POST && req->arg("token")!=token_' in source
assert source.count('session==token_')>=2 and 'session!=token_' in source
for path in ['/settings/save','/radio','/action','/wifisave','/hardware']:
 block=source[source.rindex('url==ESPHOME_F("'+path+'")'):] if path!='/wifisave' else source[source.index('url == ESPHOME_F("/wifisave")'):]
 assert 'req->method()==HTTP_POST' in block.split('{',1)[0],path
assert 'const auto mode=req->arg("mode")' in source
assert 'if(mode=="12")s.mode=12;else if(mode=="24")s.mode=24;else valid=false;' in source
assert 'valid_settings(s)' in source and 'parse_voltage' in source and 'find_first_not_of("0123456789")' in source
assert 'raw_psk_invalid' in source and "ssid.find('\\0')" in source
assert 'portal_service.close=[this](){if(this->active_)this->end();}' in source
assert 'no-store' in source and '/api-key' not in source and 'device_key_base64()' not in source
gate=source.split('if(lan_){',1)[1].split('// All writes',1)[0]
assert set(re.findall(r'ESPHOME_F\("([^"]+)"\)',gate))=={'/','/status','/settings/save','/temperature','/radio','/hardware','/ota/code','/ota/write'}
assert 'if(!read&&!write)' in gate and 'get_header("Origin")' in gate
hardware=source.split('req->arg("token")!=token_',1)[1].split('url==ESPHOME_F("/hardware")',1)[1].split('url==ESPHOME_F("/temperature")',1)[0]
assert 'std::from_chars' in hardware and 'result.ec==std::errc{}&&result.ptr==end' in hardware
assert 'unsigned key{};' in hardware and 'int value{};' in hardware and 'integer(req->arg("key"),key)' in hardware and 'integer(req->arg("value"),value)' in hardware
assert hardware.index('reply_on_loop_') < hardware.index('session!=token_') < hardware.index('upload_.armed()') < hardware.index('portal_service.hardware(key,value)')
assert 'return this->active_ && !this->lan_' in header
assert '/update' not in source and 'ota.web_server' not in (component/'__init__.py').read_text()
run=subprocess.run(['node',root/'tests/test_portal.mjs'],check=True,capture_output=True,text=True)
message=run.stdout+'PASS route contracts: physical window and deferred session checks, POST-only writes, shared production threshold validator, strict field parsing, SHOW-gated OTA routes; HTTP routing is compiled separately by the full firmware build.\n'
(reports/'consumer-portal-tests.txt').write_text(message);print(message,end='')
