#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <initializer_list>
using portMUX_TYPE=int;using esp_err_t=int;
constexpr int portMUX_INITIALIZER_UNLOCKED=0,pdTRUE=1,ESP_OK=0,portMAX_DELAY=-1;
constexpr uint8_t P4_CHASSIS=1,P4_BODY=0,P4_PARTY=2;
int canTxBarrierMutex=1;bool held=false,canTxAdministrativeHold=false,passive=false,ready=true,parkBlock=false,saveOk=true,storedPresent=false,stored=false;
uint8_t activeVehicleProfile=3,activeVehicleTopology=2;
uint32_t now=100;struct{uint32_t epoch=3;}canTxBarrierState;
void portENTER_CRITICAL(int*){}void portEXIT_CRITICAL(int*){}
int xSemaphoreTake(int,int){if(held)return 0;held=true;return pdTRUE;}void xSemaphoreGive(int){assert(held);held=false;}
uint32_t millis(){return now;}uint32_t canTxEpochSnapshot(){return canTxBarrierState.epoch;}
bool canUsbPassive(){return passive;}bool p4CanAllRunning(){return ready;}bool p4CanParkTxBlocked(){return parkBlock;}
struct Preferences{bool begin(const char*n,bool){assert(std::string(n)=="features");return true;}bool getBool(const char*k,bool d){assert(std::string(k)=="sumGpsTest");return storedPresent?stored:d;}size_t putBool(const char*k,bool b){assert(std::string(k)=="sumGpsTest");if(!saveOk)return 0;storedPresent=true;stored=b;return sizeof(bool);}void end(){}};
struct CanFrame{uint8_t bus=0,can_dlc=0,data[8]={};uint32_t can_id=0;};
CanFrame last;int sent=0,sendResult=ESP_OK;
int p4CanSendFrame(const CanFrame*f){assert(held&&!parkBlock);last=*f;sent++;return sendResult;}
struct String:std::string{using std::string::string;};
std::map<std::string,uint32_t> fields;
struct JsonWriterArduino{JsonWriterArduino(String&){fields.clear();}void boolean(const char*k,bool v){fields[k]=v;}void u32(const char*k,uint32_t v){fields[k]=v;}void finish(){}};
#include "summon_test.h"
struct{std::map<std::string,String> args;int status=0;bool hasArg(const char*k){return args.count(k);}String arg(const char*k){return args[k];}void send(int statusIn,const char*,const String&){status=statusIn;}}server;
bool httpBoolArg(const char*k,bool&v){if(!server.hasArg(k))return false;auto s=server.arg(k);if(s!="0"&&s!="1")return false;v=s=="1";return true;}
#include "summon_test_web.h"
void pack(int32_t lat,int32_t lon,uint8_t accuracy,uint8_t*d){const uint64_t bits=(uint64_t(uint32_t(lat)&0xfffffffu))|(uint64_t(uint32_t(lon)&0x1fffffffu)<<28)|(uint64_t(accuracy)<<57);for(unsigned i=0;i<8;i++)d[i]=uint8_t(bits>>(8*i));}
void rx(uint32_t id,uint8_t*d,uint8_t bus=P4_CHASSIS,uint8_t dlc=8,bool ext=false,bool rtr=false,uint32_t epoch=3){summonTestObserve(bus,id,dlc,ext,rtr,d,epoch,now);}
int main(){
 uint8_t vehicle[8],phone[8],out[8];pack(43342530,1254968,83,vehicle);pack(-12345678,98765432,17,phone);
 assert(summonTestSignedPure(0xfffffffu,28)==-1&&summonTestSignedPure(0x1fffffffu,29)==-1);
 for(int32_t lat:{-90000000,-43342530,0,43342530,90000000})for(int32_t lon:{-180000000,-1254968,0,1254968,180000000})for(unsigned accuracy=0;accuracy<128;accuracy++){
  pack(lat,lon,83,vehicle);pack(12345678,-98765432,accuracy,phone);uint8_t original[8];memcpy(original,phone,8);
  assert(summonTestCoordinatesValidPure(vehicle)&&summonTestCopyPure(vehicle,phone,out));
  assert(memcmp(out,vehicle,7)==0&&((out[7]^vehicle[7])&1u)==0&&(out[7]&0xfeu)==(phone[7]&0xfeu));assert(memcmp(phone,original,8)==0);
 }
 for(int32_t lat:{-90000001,90000001,134217727}){pack(lat,0,0,vehicle);assert(!summonTestCoordinatesValidPure(vehicle)&&!summonTestCopyPure(vehicle,phone,out));}
 for(int32_t lon:{-180000001,180000001,268435455}){pack(0,lon,0,vehicle);assert(!summonTestCoordinatesValidPure(vehicle));}
 pack(43342530,1254968,83,vehicle);pack(-12345678,98765432,17,phone);
 summonTestLoad();assert(!summonTestEnabled);rx(0x309,vehicle);rx(0x3db,phone);assert(sent==0);
 assert(summonTestSave(true));rx(0x309,vehicle);assert(sent==0);rx(0x3db,phone);assert(sent==1&&last.bus==P4_CHASSIS&&last.can_id==0x3db&&last.can_dlc==8);
 assert(memcmp(last.data,vehicle,7)==0&&(last.data[7]&0xfe)==(phone[7]&0xfe));auto echo=last;
 for(int i=0;i<3;i++){rx(0x3db,echo.data);assert(sent==2+i&&memcmp(last.data,echo.data,8)==0);}
 // A newer vehicle position is used on the next phone frame, with no TX on 0x309.
 int before=sent;pack(43346073,1251064,91,vehicle);rx(0x309,vehicle);assert(sent==before);
 rx(0x3db,echo.data);assert(sent==before+1&&memcmp(last.data,vehicle,7)==0&&(last.data[7]&0xfe)==(echo.data[7]&0xfe));
 int n=sent;for(uint8_t bus:{P4_BODY,P4_PARTY}){rx(0x309,vehicle,bus);rx(0x3db,phone,bus);}rx(0x3db,phone,P4_CHASSIS,7);rx(0x3db,phone,P4_CHASSIS,8,true);rx(0x3db,phone,P4_CHASSIS,8,false,true);assert(sent==n);
 parkBlock=true;rx(0x3db,phone);assert(sent==n);parkBlock=false;rx(0x3db,phone);assert(sent==n+1);n=sent;
 passive=true;rx(0x3db,phone);assert(sent==n);passive=false;canTxAdministrativeHold=true;rx(0x3db,phone);assert(sent==n);canTxAdministrativeHold=false;
 ready=false;rx(0x3db,phone);assert(sent==n);ready=true;held=true;rx(0x3db,phone);held=false;assert(sent==n);
 now=3100;rx(0x3db,phone);assert(sent==n+1);now=3101;rx(0x3db,phone);assert(sent==n+1);n=sent;
 rx(0x309,vehicle);activeVehicleProfile++;rx(0x3db,phone);assert(sent==n);activeVehicleProfile--;activeVehicleTopology++;rx(0x3db,phone);assert(sent==n);activeVehicleTopology--;
 canTxBarrierState.epoch=4;rx(0x3db,phone,P4_CHASSIS,8,false,false,4);assert(sent==n);rx(0x309,vehicle,P4_CHASSIS,8,false,false,4);rx(0x3db,phone,P4_CHASSIS,8,false,false,4);assert(sent==n+1);n=sent;
 summonTestObserve(P4_CHASSIS,0x3db,8,false,false,phone,4,now-101);assert(sent==n);
 pack(134217727,0,0,vehicle);rx(0x309,vehicle,P4_CHASSIS,8,false,false,4);rx(0x3db,phone,P4_CHASSIS,8,false,false,4);assert(sent==n);
 pack(0,0,0,vehicle);now=0xfffffff0u;rx(0x309,vehicle,P4_CHASSIS,8,false,false,4);now+=200;rx(0x3db,phone,P4_CHASSIS,8,false,false,4);assert(sent==n+1);n=sent;
 assert(summonTestSave(false));rx(0x3db,phone,P4_CHASSIS,8,false,false,4);assert(sent==n);summonTestEnabled=true;summonTestLoad();assert(!summonTestEnabled);
 saveOk=false;assert(!summonTestSave(true)&&!summonTestEnabled);saveOk=true;
 server.args={{"enabled","1"}};httpSummonTestUpdate();assert(server.status==200&&summonTestEnabled&&fields["sourceFresh"]==1);
 server.args["enabled"]="bad";httpSummonTestUpdate();assert(server.status==400&&summonTestEnabled);
 saveOk=false;server.args["enabled"]="0";httpSummonTestUpdate();assert(server.status==503&&summonTestEnabled);saveOk=true;
 parkBlock=true;httpSummonTestStats();assert(fields["blocked"]==1);parkBlock=false;
 sendResult=-1;rx(0x3db,phone,P4_CHASSIS,8,false,false,4);assert(summonTestTxFail==1);
 now+=3001;httpSummonTestStats();assert(fields["sourceFresh"]==0);
}
