"""R79-only standard 0x186 fallback: actual decoder, selection and retry deadline."""
from pathlib import Path
import os, subprocess, tempfile
from test_s3xy_pairing_host import source_block
ROOT=Path(__file__).resolve().parents[1]
s=(ROOT/'vehicle_logic.h').read_text(encoding='utf-8')
def fn(sig): return source_block(s,sig)
pre=r'''
#include <cassert>
#include <cstdint>
#include "summon_state_pure.h"
static uint8_t activeVehicleProfile=VEHICLE_MODEL_3_LEGACY;
static uint8_t activeVehicleTopology=VEHICLE_TOPOLOGY_TRIPLE_STANDARD;
static int stateMux=0,depth=0;static bool barrier=false;static uint32_t nowMs=10000;
#define portENTER_CRITICAL(p) ((void)(p),++depth)
#define portEXIT_CRITICAL(p) ((void)(p),--depth)
static constexpr uint32_t SUMMON_GEAR_FRESH_MS=3000,R79_AP_DAS_FRESH_MS=3000;
static int8_t gear118State=-1,gear186State=-1;
static uint8_t gear118Raw=TESLA_GEAR_INVALID,gear186Raw=TESLA_GEAR_INVALID;
static uint32_t gear118Ms=0,gear186Ms=0,lastDASStatusMillis=10000;
static bool r79NativeRetryAllowed=false;
static volatile uint32_t r79NativeRetryDeadlineMs=0,r79NativeRetryGeneration=0;
static bool activeCanBIsChassis(){return vehicleProfileCanBIsChassis(activeVehicleProfile,activeVehicleTopology);}
static bool activeProfileIsYl(){return activeVehicleProfile==VEHICLE_MODEL_YL;}
static uint32_t millis(){return nowMs;}
static bool countryOverrideAuthorizationBarrierLock(){assert(!barrier&&!depth);barrier=true;return true;}
static void countryOverrideAuthorizationBarrierUnlock(bool held){assert(held&&barrier&&!depth);barrier=false;}
static unsigned updates=0;
static void updateR79ManualSuppressionLocked(uint32_t now,bool held){assert(now==nowMs&&held&&depth==1&&barrier);++updates;}
'''
parts='\n'.join(fn(sig) for sig in ('static inline uint8_t readVehicleGear(', 'static inline int gearState(', 'static SummonGearDecisionPure r79FreshGearDecisionLocked(', 'static bool r79FreshGearRawLocked(', 'static void handle390('))
retry_stub=r'''
static bool r79RetryApAllowedLocked(uint32_t now){uint8_t raw;return r79FreshGearRawLocked(now,raw)&&raw==TESLA_GEAR_D;}
'''
main=r'''
int main(){
 const SummonGearObservationPure absent={-1,0,false},park={1,100,true},drive={0,200,true};
 for(uint8_t profile=1;profile<=5;++profile){
  const auto topology=profile==1?VEHICLE_TOPOLOGY_TRIPLE_YL:VEHICLE_TOPOLOGY_TRIPLE_STANDARD;
  auto gear=r79FreshGearPure(profile,topology,1000,absent,drive,3000);
  assert(gear.valid==(profile!=1));
  if(profile!=1)assert(!gear.parked&&gear.source==SUMMON_GEAR_186&&gear.observedMs==200);
  gear=r79FreshGearPure(profile,topology,1000,park,drive,3000);
  assert(gear.valid&&gear.parked&&gear.source==SUMMON_GEAR_118);
  // The existing global Park/Summon source remains 0x118-only.
  assert(!summonFreshGearPure(1000,absent,3000).valid);
 }
 assert(!r79FreshGearPure(0,VEHICLE_TOPOLOGY_TRIPLE_STANDARD,1000,absent,drive,3000).valid);
 assert(!r79FreshGearPure(3,VEHICLE_TOPOLOGY_TRIPLE_YL,1000,absent,drive,3000).valid);
 auto gear=r79FreshGearPure(3,VEHICLE_TOPOLOGY_TRIPLE_STANDARD,3101,park,drive,3000);
 assert(gear.valid&&gear.source==SUMMON_GEAR_186); // 118 expired;186 still fresh.
 assert(r79FreshGearPure(3,VEHICLE_TOPOLOGY_TRIPLE_STANDARD,3200,absent,drive,3000).valid);
 assert(!r79FreshGearPure(3,VEHICLE_TOPOLOGY_TRIPLE_STANDARD,3201,absent,drive,3000).valid);
 assert(!r79FreshGearPure(3,VEHICLE_TOPOLOGY_TRIPLE_STANDARD,1000,absent,{1,200,false},3000).valid);
 assert(!r79FreshGearPure(3,VEHICLE_TOPOLOGY_TRIPLE_STANDARD,1000,absent,{-1,200,true},3000).valid);
 assert(!r79FreshGearPure(3,VEHICLE_TOPOLOGY_TRIPLE_STANDARD,1000,absent,{1,0,true},3000).valid);
 assert(r79FreshGearPure(3,VEHICLE_TOPOLOGY_TRIPLE_STANDARD,10,absent,{1,UINT32_MAX-100,true},3000).valid);
 uint8_t data[8]={},raw=0;
 // Actual production decoder: byte2 bits5..7 for each real P/R/N/D value.
 for(uint8_t g: {uint8_t(TESLA_GEAR_P),uint8_t(TESLA_GEAR_R),uint8_t(TESLA_GEAR_N),uint8_t(TESLA_GEAR_D)}){
  data[2]=uint8_t(g<<5);handle390(data);
  assert(r79FreshGearRawLocked(nowMs,raw)&&raw==g);
  assert(gear186Ms==nowMs&&gear186State==(g==TESLA_GEAR_P?1:0));
 }
 const auto count=updates;data[2]=0;handle390(data);handle390(nullptr);assert(updates==count);
 activeVehicleProfile=VEHICLE_MODEL_YL;activeVehicleTopology=VEHICLE_TOPOLOGY_TRIPLE_YL;
 data[2]=uint8_t(TESLA_GEAR_P<<5);handle390(data);assert(updates==count);
 assert(!r79FreshGearRawLocked(nowMs,raw));
 activeVehicleProfile=VEHICLE_MODEL_3_LEGACY;activeVehicleTopology=VEHICLE_TOPOLOGY_TRIPLE_STANDARD;
 gear118Raw=TESLA_GEAR_P;gear118State=1;gear118Ms=10000;
 assert(r79FreshGearRawLocked(nowMs,raw)&&raw==TESLA_GEAR_P);
 nowMs=13001;data[2]=uint8_t(TESLA_GEAR_D<<5);handle390(data);
 assert(r79FreshGearRawLocked(nowMs,raw)&&raw==TESLA_GEAR_D);
 // Native retry expiry must follow the selected fallback timestamp, not stale118.
 r79NativeRetryPermissionPublishLocked(nowMs);
 assert(r79NativeRetryAllowed&&r79NativeRetryDeadlineMs==13000);
 lastDASStatusMillis=nowMs;r79NativeRetryPermissionPublishLocked(nowMs);
 assert(r79NativeRetryDeadlineMs==16001);
 nowMs=16002;assert(!r79FreshGearRawLocked(nowMs,raw));
}
'''
# initializer_list supports the explicit raw-gear iteration.
code='#include <initializer_list>\n'+pre+parts+retry_stub+fn('static void r79NativeRetryPermissionPublishLocked(')+main
with tempfile.TemporaryDirectory() as td:
 p=Path(td)/'fallback.cpp';out=Path(td)/'fallback';p.write_text(code)
 subprocess.run([os.environ.get('CXX','/usr/bin/g++'),'-std=c++17','-Wall','-Wextra','-Werror','-I'+str(ROOT),str(p),'-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
runtime=(ROOT/'can_runtime.h').read_text(encoding='utf-8')
assert runtime.count('handle390(f.data)')==1
assert 'f.data_length_code >= 3 && f.data_length_code <= 8) handle390(f.data)' in runtime
reset=source_block(runtime,'static void invalidateCanTxStateInternal(')
for field in ('gear186State = -1;', 'gear186Raw = TESLA_GEAR_INVALID;', 'gear186Ms = 0;'):
 assert field in reset
print('PASS standard-only R79 fallback, primary precedence, freshness/wrap, real decoder, YL exclusion and retry deadline')
