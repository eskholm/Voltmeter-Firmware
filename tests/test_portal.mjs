import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
const html=fs.readFileSync(new URL('../firmware/components/captive_portal/portal.html',import.meta.url),'utf8');
const source=html.match(/<script>([\s\S]*?)<\/script>/)[1];
class Element {
 constructor(){this.value='';this.checked=false;this.textContent='';this.options=[];this.elements={};this.dataset={};this.style={};}
 replaceChildren(...children){this.options=children;}
 add(option){this.options.push(option);}
}
const ids={};for(const id of ['feedback','status','identity','settings','wifi','networks','scan','radio','radio-mode','trim','offset','provision','maintenance','ota','getcode','pin','image','upgrade','install','progress','result','access','mode','mode-choice-note','battery-mode','mode-notice','profile12','profile24'])ids[id]=new Element();
for(const id of ['hardware-panel','hardware','hw-key','hw-number','hw-choice','hw-range','hw-result','history'])ids[id]=new Element();
for(const name of ['name','warning12','critical12','warning24','critical24','report_minutes','audible','mode'])ids.settings.elements[name]=new Element();
ids.mode=ids.settings.elements.mode;
for(const name of ['ssid','psk'])ids.wifi.elements[name]=new Element();
const actions=['test','report','buzzer','defaults','done'].map(action=>Object.assign(new Element(),{dataset:{action}}));
const calls=[],timers=new Map();let now=1000000,interval,confirmResult=true,statusFailure=false,saveFailure=false,scanFailure=false,nextTimer=0;
const status={token:'session-token',device_name:'Car <A>',warning12:12,critical12:10.5,warning24:24,critical24:21,report_minutes:60,audible:true,voltage:12.65,temperature:2,valid:true,radio_mode:'Both',mode:'Unconfigured',mode_value:0,mode_mismatch:'Unconfigured',alarm:'Normal',revision:'git-sha',identifier:'AABBCC123456',wifi_connected:false,ha_connected:false,feedback:'Ready'};
status.hardware=[['BLE TX power (dBm)',3,-12,9,3,[]],['Wi-Fi power save',1,0,2,1,['NONE','LIGHT','HIGH']]];
status.history=[[60,12.432,null],[0,null,-1.5]];
class FormData {
 constructor(form){this.rows=Object.entries(form.elements).filter(([name,e])=>name!=='audible'||e.checked).map(([name,e])=>[name,name==='audible'?'on':e.value]);}
 [Symbol.iterator](){return this.rows[Symbol.iterator]();}
}
const sandbox={document:{getElementById:id=>ids[id],querySelectorAll:()=>actions},Date:{now:()=>now},URLSearchParams,FormData,AbortController,
 Option:class {constructor(text,value){this.text=text;this.value=value;}},confirm:()=>confirmResult,
 setTimeout:(f,ms)=>{const n=++nextTimer;timers.set(n,{f,ms});return n;},clearTimeout:n=>timers.delete(n),setInterval:f=>{interval=f;},
 fetch:async(path,options)=>{
  calls.push({path,options});
  let body='',ok=true;
  if(path==='/status'){if(statusFailure)throw Error('offline');body=JSON.stringify(status);}
  else if(path==='/config.json'){if(scanFailure)throw Error('scan unavailable');body=JSON.stringify({aps:[{}, {ssid:'Home Wi-Fi',rssi:-45},{ssid:'<img src=x>',rssi:-55}]});}
  else if(path==='/settings/save'){ok=!saveFailure;body=ok?'Settings saved':'Not saved. Critical + hysteresis must remain below Warning.';if(ok){status.mode_value=Number(options.body.get('mode'));status.mode=status.mode_value+'V';status.mode_mismatch='Uncertain';}}
  else if(path==='/radio'){status.radio_mode=options.body.get('mode');body='Radio mode saved';}
  else if(path==='/hardware'){
   ok=!saveFailure;body=ok?'Hardware setting saved':'Hardware setting not saved';
   if(ok)status.hardware[options.body.get('key')][1]=Number(options.body.get('value'));
  }
  else if(path==='/temperature')body='Temperature offset saved';
  else if(path==='/wifisave')body='Wi-Fi saved. Reconnect to the hotspot for results.';
  else if(path==='/action'){body='Action accepted';if(options.body.get('action')==='defaults')Object.assign(status,{device_name:'Voltmeter',warning12:12,critical12:10.5,warning24:24,critical24:21,report_minutes:60,audible:true,radio_mode:'Both',mode:'Unconfigured',mode_value:0,mode_mismatch:'Unconfigured'});}
  else throw Error('Unexpected route '+path);
  return {ok,text:async()=>body};
 }};
vm.createContext(sandbox);vm.runInContext(source,sandbox);
const settle=async()=>{for(let i=0;i<8;i++)await Promise.resolve();};
const submit={preventDefault(){}};
await settle();await settle();
assert.match(ids.status.textContent,/12\.65 V/);assert.match(ids.status.textContent,/2\.0 °C/);assert.match(ids.status.textContent,/Mode: Unconfigured/);assert.equal(ids['battery-mode'].textContent,'Unconfigured');assert.match(ids['mode-notice'].textContent,/alarms are disabled/);assert.equal(ids.settings.elements.mode.value,'','Factory-new UI must not preconfirm either mode');
assert.equal(ids.settings.elements.name.value,'Car <A>');assert.equal(ids.settings.elements.audible.checked,true);
assert.equal(ids.networks.options[2].text,'<img src=x> (-55 dBm)');assert(!calls.some(c=>c.path==='/api-key'));
assert.match(ids.history.textContent,/0\s+—\s+-1\.50\n\s*60\s+12\.432\s+—/);
const key=ids['hw-key'],num=ids['hw-number'],choice=ids['hw-choice'];
assert.equal(key.options.length,2);assert.equal(num.value,'3');assert.equal(num.min,-12);assert.equal(num.step,3);
assert(choice.hidden&&choice.disabled&&!num.disabled&&!num.hidden);
for(const value of ['','-13','10','-11','0.5','2e0','1x']){
 num.value=value;await ids.hardware.onsubmit(submit);
 assert(!calls.some(c=>c.path==='/hardware'));
}
num.value='-9';num.oninput();await interval();assert.equal(num.value,'-9');
await ids.hardware.onsubmit(submit);
let hw=calls.filter(c=>c.path==='/hardware').at(-1);
assert.equal(hw.options.method,'POST');
assert.deepEqual(Object.fromEntries(hw.options.body),{key:'0',value:'-9',token:'session-token'});
assert.equal(status.hardware[0][1],-9);assert.match(ids['hw-result'].textContent,/Hardware setting saved/);
status.hardware[0][1]=6;await interval();assert.equal(num.value,'6','Refresh an unedited value changed through HA');
key.value='1';key.onchange();assert(num.hidden&&num.disabled&&!choice.disabled&&!choice.hidden);
assert.equal(choice.options[1].text,'LIGHT');assert.equal(choice.value,'1');
choice.value='0';choice.onchange();saveFailure=true;await ids.hardware.onsubmit(submit);
assert.match(ids['hw-result'].textContent,/not saved/);await interval();assert.equal(choice.value,'0');assert.equal(status.hardware[1][1],1);
saveFailure=false;
assert.equal(timers.size,0,'Successful requests cancel their bounded network timer');
ids.networks.value='Home Wi-Fi';ids.networks.onchange();assert.equal(ids.wifi.elements.ssid.value,'Home Wi-Fi');
// First setup requires an explicit operational mode. Unknown/internal0 modes cannot save.
let before=calls.length;
for(const mode of ['', '0','6','13','48']){ids.settings.elements.mode.value=mode;await ids.settings.onsubmit(submit);assert.equal(calls.length,before);assert.match(ids.feedback.textContent,/Choose 12 V or 24 V/);}
ids.settings.elements.mode.value='12';ids.mode.onchange();assert.equal(calls.length,before,'Choosing a mode must not save automatically');assert.equal(ids.profile12.style.order,'1');
// Production form posts both independent profiles, interval, audible and selected mode.
Object.assign(ids.settings.elements.warning12,{value:'12.15'});Object.assign(ids.settings.elements.critical12,{value:'10.25'});
Object.assign(ids.settings.elements.warning24,{value:'24.5'});Object.assign(ids.settings.elements.critical24,{value:'21.5'});
ids.settings.elements.report_minutes.value='240';ids.settings.elements.audible.checked=false;
await ids.settings.onsubmit(submit);let call=calls.filter(c=>c.path==='/settings/save').at(-1);assert.equal(call.path,'/settings/save');assert.equal(call.options.method,'POST');
assert.equal(call.options.body.get('token'),'session-token');assert.equal(call.options.body.get('warning12'),'12.15');assert.equal(call.options.body.get('critical12'),'10.25');assert.equal(call.options.body.get('warning24'),'24.5');assert.equal(call.options.body.get('critical24'),'21.5');assert.equal(call.options.body.get('audible'),'0');assert.equal(call.options.body.get('report_minutes'),'240');assert.equal(call.options.body.get('mode'),'12');assert.equal(ids['battery-mode'].textContent,'12 V');
assert.equal(ids.feedback.textContent,'Settings saved');await interval();assert.equal(ids.feedback.textContent,'Settings saved','Polling must not immediately hide save feedback');
assert.equal(ids.settings.elements.warning12.value,'12.15','Polling must not overwrite unsaved edits');
// The other profile stays editable and is never discarded when selection changes.
ids.settings.elements.mode.value='24';ids.mode.onchange();assert.equal(ids.profile24.style.order,'1');assert.equal(ids.profile12.style.order,'2');assert.equal(ids.settings.elements.warning12.value,'12.15');assert.equal(ids.settings.elements.warning24.value,'24.5');
assert.match(ids['mode-choice-note'].textContent,/not saved/);assert.equal(ids['battery-mode'].textContent,'12 V','Unsaved mode selection must not change current-device status');
await ids.settings.onsubmit(submit);call=calls.filter(c=>c.path==='/settings/save').at(-1);assert.equal(call.options.body.get('mode'),'24');assert.equal(call.options.body.get('warning12'),'12.15');assert.equal(call.options.body.get('warning24'),'24.5');assert.equal(ids['battery-mode'].textContent,'24 V');
status.mode_mismatch='Possible mismatch';await interval();assert.match(ids['mode-notice'].textContent,/Possible mismatch/);

saveFailure=true;await ids.settings.onsubmit(submit);assert.match(ids.feedback.textContent,/Not saved/);await interval();assert.match(ids.feedback.textContent,/Not saved/);saveFailure=false;
status.valid=false;status.voltage=12.65;now+=9000;await interval();assert.match(ids.status.textContent,/Battery: unavailable/,'Validity controls display even if a cached numeric value exists');
statusFailure=true;await interval();assert.match(ids.status.textContent,/status unavailable/);assert(!ids.status.textContent.includes('12.65'));statusFailure=false;
scanFailure=true;await ids.scan.onclick();assert.match(ids.feedback.textContent,/enter the network name manually/);scanFailure=false;
// Password stays in a POST body; it never becomes a URL or GET parameter.
ids.wifi.elements.ssid.value='Home';ids.wifi.elements.psk.value='password';await ids.wifi.onsubmit(submit);call=calls.at(-1);assert.equal(call.path,'/wifisave');assert.equal(call.options.method,'POST');assert.equal(call.options.body.get('psk'),'password');assert.equal(call.options.body.get('token'),'session-token');
for(const action of ['test','report','buzzer','done']){await actions.find(b=>b.dataset.action===action).onclick();call=calls.at(-1);assert.equal(call.path,'/action');assert.equal(call.options.body.get('action'),action);assert.equal(call.options.method,'POST');}
let previous=calls.length;confirmResult=false;await actions.find(b=>b.dataset.action==='defaults').onclick();assert.equal(calls.length,previous);
confirmResult=true;await actions.find(b=>b.dataset.action==='defaults').onclick();assert.equal(ids.settings.elements.name.value,'Voltmeter');assert.equal(ids.settings.elements.audible.checked,true);assert.equal(ids.settings.elements.report_minutes.value,60);assert.equal(ids.settings.elements.mode.value,'');assert.equal(ids['battery-mode'].textContent,'Unconfigured');assert.match(ids.feedback.textContent,/Choose and save 12 V or 24 V/);
status.mode_value=6;status.mode='6V';vm.runInContext('loaded=false',sandbox);await interval();assert.equal(ids.settings.elements.mode.value,'');assert.equal(ids['battery-mode'].textContent,'Unconfigured','Unknown status mode must not be treated as an operational mode');
assert(!html.includes('/api-key')&&!html.includes('showkey'));
status.lan=true;status.trim=-1.5;
before=calls.length;vm.runInContext('loaded=false',sandbox);await interval();await settle();await settle();
assert(ids.provision.hidden&&ids.maintenance.hidden);
assert(!calls.slice(before).some(c=>c.path==='/config.json'));
assert.equal(ids['radio-mode'].value,'Both');ids['radio-mode'].value='Bluetooth';await ids.radio.onsubmit(submit);
const radio=calls.find(c=>c.path==='/radio');assert.equal(radio.options.body.get('mode'),'Bluetooth');assert.equal(radio.options.body.get('token'),'session-token');
assert.equal(status.radio_mode,'Bluetooth');
assert.equal(ids.offset.value,-1.5);ids.offset.value='0.8';await ids.trim.onsubmit(submit);
const trim=calls.find(c=>c.path==='/temperature');assert.equal(trim.options.body.get('offset'),'0.8');
assert.equal(trim.options.body.get('token'),'session-token');
key.value='1';key.onchange();choice.value='2';choice.onchange();await ids.hardware.onsubmit(submit);
hw=calls.filter(c=>c.path==='/hardware').at(-1);
assert.deepEqual(Object.fromEntries(hw.options.body),{key:'1',value:'2',token:'session-token'});
assert.equal(status.hardware[1][1],2);
status.hardware=[];status.history=[];await interval();assert(ids['hardware-panel'].hidden);assert.match(ids.history.textContent,/No readings/);
console.log('PASS hardware numeric and choice inputs, range/step checks, POST token, LAN and setup, saved/failed responses, polling, newest-first RTC history and missing readings.');
assert(calls.every(c=>c.options.cache==='no-store'));assert(!html.includes('innerHTML'));assert.match(html,/width=device-width/);assert.match(html,/Wi-Fi, device identity and factory calibration/);
assert.equal(timers.size,0);console.log('PASS actual embedded portal JavaScript: explicit12/24 selection and Unconfigured/unknown-mode safety, both-profile preservation/reordering, mode diagnostics/default reset, independent-profile POSTs/nonce/mute/interval, safe status and invalid readings, scan and manual SSID, password POST, save errors retained, unsaved edits preserved, all actions/default confirmation/LAN role/temperature correction, bounded fetch timers. DOM and Fetch mocked; smartphone/AP/HTTP concurrency NOT VERIFIED.');
