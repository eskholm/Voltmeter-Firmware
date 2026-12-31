#pragma once
#include "battery_policy.h"
#include "hourly_schedule.h"
#include <algorithm>
namespace voltmeter {
// A25s monitor wake deadline reserves5s for boot/acquisition; qualify completed samples<=30s.
static constexpr uint64_t MEASURE_MS=1800000,MONITOR_MS=25000,CONFIRM_MS=10000;
static constexpr float LOCAL_SOUND_MIN_V=8.0f;
enum class Alarm:uint8_t {NORMAL,WARNING,CRITICAL};
inline Alarm alarm(const PolicyState &s){return s.critical?Alarm::CRITICAL:s.low?Alarm::WARNING:Alarm::NORMAL;}
inline const char *alarm_name(Alarm a){return a==Alarm::CRITICAL?"Critical":a==Alarm::WARNING?"Warning":"Normal";}
inline void advance(uint64_t &deadline,uint64_t now,uint64_t period) {
 if(!deadline)deadline=now;
 if(deadline<=now)deadline+=((now-deadline)/period+1)*period;
}
enum class ModeConsistency:uint8_t {UNCONFIGURED,CONSISTENT,UNCERTAIN,POSSIBLE_MISMATCH,UNAVAILABLE};
inline const char *consistency_name(ModeConsistency c) {
 switch(c){case ModeConsistency::UNCONFIGURED:return "Unconfigured";case ModeConsistency::CONSISTENT:return "Consistent";case ModeConsistency::UNCERTAIN:return "Uncertain";case ModeConsistency::POSSIBLE_MISMATCH:return "Possible mismatch";default:return "Unavailable";}
}
struct AlarmRuntime {uint32_t magic{};uint8_t invalid_retries{};float last_voltage{NAN};bool valid{};bool exceptional{};bool refresh_pending{};uint32_t sequence{};uint64_t mismatch_since{};uint8_t mismatch_samples{};ModeConsistency consistency{ModeConsistency::UNCONFIGURED};};
inline void evaluate_consistency(AlarmRuntime &r,uint64_t now,float v,uint8_t mode) {
 if(!operational_mode(mode)){r.consistency=ModeConsistency::UNCONFIGURED;r.mismatch_samples=0;r.mismatch_since=0;return;}
 if(!std::isfinite(v)||v<5||v>40){r.consistency=ModeConsistency::UNAVAILABLE;r.mismatch_samples=0;r.mismatch_since=0;return;}
 if(mode==12&&v>=20){
  if(!r.mismatch_samples){r.mismatch_samples=1;r.mismatch_since=now;}
  else if(now-r.mismatch_since>=30000)r.mismatch_samples=2;
  r.consistency=r.mismatch_samples>=2?ModeConsistency::POSSIBLE_MISMATCH:ModeConsistency::UNCERTAIN;
 }else{
  r.mismatch_samples=0;r.mismatch_since=0;
  // A low24V reading can be severe discharge, not proof of a12V battery.
  r.consistency=((mode==24&&v<20)||(mode==12&&v>18))?ModeConsistency::UNCERTAIN:ModeConsistency::CONSISTENT;
 }
}
inline void initialize_schedule(Schedule &s,PolicyState &p,AlarmRuntime &r,uint64_t now,bool rtc_valid,const UserSettings &cfg) {
 if(!rtc_valid||r.magic!=0x564d5254){s={};p={};r={};r.magic=0x564d5254;s.initialized=true;s.next_ms=now;s.measurement_ms=now;}
 s.interval_ms=static_cast<uint32_t>(cfg.report_minutes)*60000;
}
inline bool measurement_due(const Schedule &s,uint64_t now) {
 return (s.measurement_ms<=now)||(s.confirmation_ms&&s.confirmation_ms<=now)||(s.monitor_ms&&s.monitor_ms<=now);
}
inline void apply_settings(Schedule &s,PolicyState &p,AlarmRuntime &r,const UserSettings &before,const UserSettings &after,uint64_t now) {
 if(before.report_minutes!=after.report_minutes){s.interval_ms=after.report_minutes*60000UL;s.next_ms=now+s.interval_ms;}
 if(before.mode!=after.mode){
  r.refresh_pending=true;p={};s.confirmation_ms=s.monitor_ms=s.beep_ms=0;
  r.invalid_retries=0;r.last_voltage=NAN;r.valid=false;r.exceptional=false;r.mismatch_samples=0;r.mismatch_since=0;r.consistency=operational_mode(after.mode)?ModeConsistency::UNAVAILABLE:ModeConsistency::UNCONFIGURED;
 }
 if(before.warning12!=after.warning12||before.warning24!=after.warning24||before.critical12!=after.critical12||before.critical24!=after.critical24){p.low_samples=p.critical_samples=0;r.refresh_pending=true;}
 if(!after.audible)s.beep_ms=0;
 else if(!before.audible&&alarm(p)!=Alarm::NORMAL)s.beep_ms=now;
 (void)r;
}
inline Decision measured(Schedule &s,PolicyState &p,AlarmRuntime &r,uint64_t now,float v,float nominal,const UserSettings &cfg) {
 const auto previous=alarm(p);const auto prior_nominal=p.nominal;
 auto d=decide(v,nominal,p,cfg);evaluate_consistency(r,now,v,static_cast<uint8_t>(nominal));r.valid=d.valid;if(d.valid)r.last_voltage=v;++r.sequence;
 if(s.measurement_ms<=now)advance(s.measurement_ms,now,MEASURE_MS);
 if(nominal==0){
  s.confirmation_ms=s.monitor_ms=s.beep_ms=0;r.invalid_retries=0;r.exceptional=false;
  return d; // Measure/display/report normally; no arbitrary profile or retry wake loop.
 }
 if(!d.valid){
  // Keep the active profile in RTC even if J1 has never been connected.
  // Otherwise begin() sees a profile change and restarts the retries on every wake.
  if(!p.nominal&&operational_mode(cfg.mode)&&nominal==cfg.mode)p.nominal=cfg.mode;
  // Break a qualifying run, preserve confirmed alarms, retry at2s at most3 times.
  p.low_samples=p.critical_samples=0;
  if(r.invalid_retries<3){++r.invalid_retries;s.confirmation_ms=now+2000;}else s.confirmation_ms=0;
  if(alarm(p)!=Alarm::NORMAL)s.monitor_ms=now+MONITOR_MS;
  return d;
 }
 r.invalid_retries=0;s.confirmation_ms=0;
 if((p.low_samples==1&&!p.low)||(p.critical_samples==1&&!p.critical))s.confirmation_ms=now+CONFIRM_MS;
 const auto current=alarm(p);
 if(current!=Alarm::NORMAL)s.monitor_ms=now+MONITOR_MS;else s.monitor_ms=0;
 if(current!=previous||prior_nominal!=p.nominal){s.beep_ms=(current==Alarm::NORMAL||!cfg.audible)?0:now;if(current==Alarm::CRITICAL)r.exceptional=true;}
 if(!cfg.audible||current==Alarm::NORMAL)s.beep_ms=0;
 else if(!s.beep_ms)s.beep_ms=now;
 return d;
}
struct Pattern {Alarm playing{Alarm::NORMAL};uint64_t started{};bool active{};};
inline bool sound_tick(Schedule &s,const PolicyState &p,const AlarmRuntime &r,Pattern &pattern,uint64_t now,const UserSettings &cfg,unsigned style=0) {
 const auto state=alarm(p);
 // Radio floor10.4V is deliberately separate from the conservative local8V floor.
 const bool voltage_ok=std::isfinite(r.last_voltage)&&r.last_voltage>=LOCAL_SOUND_MIN_V;
 // An invalid sample does not cancel a previously confirmed alarm. Runtime retains
 // last good voltage separately when sampling fails, rather than claiming NAN is safe.
 if(!operational_mode(cfg.mode)||!cfg.audible||state==Alarm::NORMAL||!voltage_ok){pattern={};s.beep_ms=0;return false;}
 if(pattern.active&&pattern.playing!=state)pattern={};
 if(!s.beep_ms)s.beep_ms=now;
 if(!pattern.active&&s.beep_ms<=now){pattern={state,now,true};advance(s.beep_ms,now,state==Alarm::CRITICAL?3000:5000);}
 if(!pattern.active)return false;
 const auto elapsed=now-pattern.started;
 // Preserve the five/three-second wake cadence for all local alarm styles.
 if(style==1){
  if(elapsed>=(state==Alarm::CRITICAL?300UL:100UL)){pattern.active=false;return false;}
  return elapsed<100||elapsed>=200;
 }
 if(style==2&&state==Alarm::CRITICAL){
  if(elapsed>=750){pattern.active=false;return false;}
  return elapsed%300<150;
 }
 const auto end=state==Alarm::CRITICAL?450:150;
 if(elapsed>=static_cast<uint64_t>(end)){pattern.active=false;return false;}
 return elapsed<150||(state==Alarm::CRITICAL&&elapsed>=300);
}
}
