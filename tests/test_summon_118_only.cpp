#include <cassert>
#include <cstdint>
#include "summon_state_pure.h"
int main(){
 for(uint8_t profile=1;profile<=5;profile++){
  const auto route=summonRoutePure(profile,profile==1?VEHICLE_TOPOLOGY_TRIPLE_YL:VEHICLE_TOPOLOGY_TRIPLE_STANDARD);
  assert(route.valid&&!route.allow186Fallback);
  assert(route.gearBusMask==(profile==1?SUMMON_BUS_A:SUMMON_BUS_B));
 }
 auto parked=summonFreshGearPure(1000,{1,100,true},3000);
 assert(parked.valid&&parked.parked&&parked.source==SUMMON_GEAR_118);
 auto driving=summonFreshGearPure(1000,{0,100,true},3000);
 assert(driving.valid&&!driving.parked&&driving.source==SUMMON_GEAR_118);
 assert(summonFreshGearPure(3100,{1,100,true},3000).valid);
 assert(!summonFreshGearPure(3101,{1,100,true},3000).valid);
 assert(!summonFreshGearPure(1000,{1,100,false},3000).valid);
 assert(!summonFreshGearPure(1000,{-1,100,true},3000).valid);
 SummonConfirmedGearLatchPure latch={};
 summonGearLatchApplyDecisionPure(latch,driving);
 summonGearLatchApplyDecisionPure(latch,summonFreshGearPure(3101,{1,100,true},3000));
 assert(latch.state==SUMMON_CONFIRMED_GEAR_NON_PARK); // Silence cannot fabricate PARK.
 auto wrapped=summonFreshGearPure(10,{1,UINT32_MAX-100,true},3000);
 assert(wrapped.valid&&wrapped.parked);
}
