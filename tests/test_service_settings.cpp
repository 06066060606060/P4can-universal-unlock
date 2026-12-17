#include <cassert>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <cstdio>
using portMUX_TYPE=int;using esp_err_t=int;
constexpr int portMUX_INITIALIZER_UNLOCKED=0,pdTRUE=1,ESP_OK=0,ESP_ERR_INVALID_STATE=-1,CAN_TX_FRESH_BOTH=3;
constexpr uint8_t P4_CHASSIS=1,P4_BODY=0,P4_PARTY=2;
#define pdMS_TO_TICKS(x) (x)
int canTxBarrierMutex=1;bool held=false,canTxAdministrativeHold=false,twaiReady=true,passive=false,ready=true,admission=true,fresh=true;
bool ylProfile=false;bool activeProfileIsYl(){return ylProfile;}
uint32_t now=100;struct{uint32_t epoch=3;}canTxBarrierState;
void portENTER_CRITICAL(int*){}void portEXIT_CRITICAL(int*){}
int xSemaphoreTake(int,int){if(held)return 0;held=true;return 1;}void xSemaphoreGive(int){assert(held);held=false;}
uint32_t millis(){return now;}bool canUsbPassive(){return passive;}bool p4CanAllRunning(){return ready;}
uint8_t route=1;uint8_t p4CanBusB(){return route;}bool twaiNonSummonAdmissionOpen(){return admission;}
template<class T>bool canTxBarrierAllowsMaskedPure(T,uint32_t e,int){return e==3&&fresh;}
struct twai_message_t{uint32_t identifier=0x3fd,flags=0;uint8_t data_length_code=8,data[8]={};};
struct CanFrame{uint32_t can_id=0x3fd;uint8_t can_dlc=8,bus=1,data[8]={};};
uint8_t last[8],lastBus=255,lastDlc=0;uint32_t lastId=0;int sent=0,sendResult=0;
int p4CanSendB(const twai_message_t*f,int){assert(held);memcpy(last,f->data,8);sent++;return 0;}
constexpr uint8_t P4_CAN_TX_SOURCE_TLSSC_RESTORE=0xf1u;
int p4CanSendFrame(const CanFrame*f,uint8_t source=0){assert(source==0||source==P4_CAN_TX_SOURCE_TLSSC_RESTORE);assert(held);lastBus=f->bus;lastId=f->can_id;lastDlc=f->can_dlc;memcpy(last,f->data,8);sent++;return sendResult;}
void canBTraceRecordTx(const twai_message_t*,int){}
#include <map>
#include <string>
bool writeOk=true;std::map<std::string,bool> nvs;
struct Preferences{bool begin(const char*,bool){return true;}bool getBool(const char*k,bool d){return nvs.count(k)?nvs[k]:d;}size_t putBool(const char*k,bool v){if(!writeOk)return 0;nvs[k]=v;return sizeof(bool);}void end(){}};
uint8_t activeVehicleProfile=3;bool vehicleProfileValid(uint8_t id){return id>=1&&id<=5;}
int stateMux=0;bool apKnown=true,dasAutopilotStateValid=true;uint8_t dasAutopilotState4=0;
bool r79ApDasFreshLocked(uint32_t){return apKnown;}
bool dasStateApActivePure(bool valid,uint8_t state){return valid&&state>=3&&state<=6;}

uint32_t canTxEpochSnapshot(){return canTxBarrierState.epoch;}
#include "service_settings.h"
int main(){
 serviceSettingsLoad();assert(!chinaRestoreEnabled); // Restore defaults OFF.
 assert(serviceSettingsEnter()==0&&sent==1&&lastBus==0&&lastId==0x339&&lastDlc==8);
 for(int i=0;i<8;i++)assert(last[i]==(i==5?0x80:0));
 int n=sent;serviceSettingsLoad();assert(sent==n);
 passive=true;assert(serviceSettingsEnter()!=0&&sent==n);passive=false;
 assert(serviceSettingsSetRestore(true));chinaRestoreEnabled=false;serviceSettingsLoad();assert(chinaRestoreEnabled);
 uint8_t data[8]={};
 for(uint8_t dlc:{6,8})for(int byte=0;byte<256;byte++){
  for(int i=0;i<8;i++)data[i]=byte+i;
  const int before=sent;const uint32_t okBefore=chinaRestoreTxOk,failBefore=chinaRestoreTxFail;
  uint8_t original[8];memcpy(original,data,8);
  chinaRestoreEcho(1,0x331,dlc,data,3,now);
  assert(memcmp(original,data,8)==0&&!held);
  if((byte&0x3f)==0x1b){
    assert(sent==before&&chinaRestoreTxOk==okBefore&&chinaRestoreTxFail==failBefore);
    continue;
  }
  assert(sent==before+1&&chinaRestoreTxOk==okBefore+1);
  assert(lastBus==1&&lastId==0x331&&lastDlc==dlc);
  assert(last[0]==((data[0]&0xc0)|0x1b));for(int i=1;i<dlc;i++)assert(last[i]==data[i]);
 }
 n=sent;chinaRestoreEcho(0,0x331,6,data,3,now);chinaRestoreEcho(1,0x331,7,data,3,now);chinaRestoreEcho(1,0x331,6,data,2,now);assert(sent==n);
 canTxAdministrativeHold=true;chinaRestoreEcho(1,0x331,6,data,3,now);assert(sent==n);canTxAdministrativeHold=false;
 passive=true;chinaRestoreEcho(1,0x331,6,data,3,now);assert(sent==n);passive=false;
 writeOk=false;assert(!serviceSettingsSetRestore(false)&&chinaRestoreEnabled);writeOk=true;
 assert(serviceSettingsSetRestore(false));chinaRestoreEcho(1,0x331,6,data,3,now);assert(sent==n);

 // Normal echo retains the profile-specific route and never sends stock 3/3.
 assert(serviceSettingsSetRestore(true));ylProfile=true;
 memset(data,0,8);n=sent;
 chinaRestoreEcho(P4_CHASSIS,0x331,8,data,3,now);assert(sent==n);
 chinaRestoreEcho(P4_PARTY,0x331,8,data,3,now);assert(sent==n+1&&lastBus==P4_PARTY);
 data[0]=0x9b;chinaRestoreEcho(P4_PARTY,0x331,8,data,3,now);assert(sent==n+1);
 data[0]=0;now+=101;chinaRestoreEcho(P4_PARTY,0x331,8,data,3,now-101);assert(sent==n+1);
 canTxBarrierState.epoch=4;chinaRestoreEcho(P4_PARTY,0x331,8,data,3,now);assert(sent==n+1);
 chinaRestoreEcho(P4_PARTY,0x331,8,data,4,now);assert(sent==n+2);

 // Classic echo retains all transport guards and never schedules replay.
 ylProfile=false;route=P4_CHASSIS;assert(serviceSettingsSetRestore(true));data[0]=0x80;n=sent;
 ready=false;chinaRestoreEcho(P4_CHASSIS,0x331,8,data,4,now);assert(sent==n);ready=true;
 held=true;chinaRestoreEcho(P4_CHASSIS,0x331,8,data,4,now);assert(sent==n);held=false;
 admission=false;chinaRestoreEcho(P4_CHASSIS,0x331,8,data,4,now);assert(sent==n);admission=true;
 sendResult=-1;auto failures=chinaRestoreTxFail;chinaRestoreEcho(P4_CHASSIS,0x331,8,data,4,now);assert(sent==n+1&&chinaRestoreTxFail==failures+1);sendResult=0;
 n=sent;chinaRestoreEcho(P4_CHASSIS,0x80000331u,8,data,4,now);chinaRestoreEcho(P4_CHASSIS,0x40000331u,8,data,4,now);assert(sent==n);
 assert(serviceSettingsSetRestore(false));n=sent;now+=10000;chinaRestoreEcho(P4_CHASSIS,0x331,8,data,4,now);assert(sent==n);
 puts("PASS classic Restore echo: fields preserved, both profile routes, DLC6/8, no redundant stock echo, OFF/persistence/failure and transport guards");
 return 0;
}
