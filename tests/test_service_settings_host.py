"""Run actual service producers, HTTP handlers and P4 transport on deterministic host peripherals."""
from pathlib import Path
import os,re,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
cpp=(root/'tests/test_service_settings.cpp').read_text(encoding='utf8')
transport=(root/'p4_can.h').read_text(encoding='utf8');a=transport.index('static esp_err_t p4CanSendFrame(');b=transport.index('\n}',a)+2;transport=transport[a:b]
a=cpp.index('int p4CanSendFrame(');b=cpp.index('\n',a)
cpp=cpp[:a]+cpp[b:]
cpp=cpp.replace('struct twai_message_t{','struct twai_message_t{bool extd=false,rtr=false;')
marker='#include "service_settings.h"'
fakes=r'''
#include "p4_can_mode_pure.h"
constexpr int ESP_ERR_INVALID_ARG=-2;
constexpr uint8_t P4_CAN_COUNT=3;
bool parkBlocked=false;
bool p4CanParkTxBlocked(){return parkBlocked;}
uint8_t p4CanBusA(){return ylProfile?P4_PARTY:P4_BODY;}
int p4CanHandles[3]={1,2,3};uint32_t p4CanTxAccepted[3]={},p4CanTxRejected[3]={};
int directAttempts=0,queuedAttempts=0;
int recordTx(int h,const twai_message_t*f){assert(held);lastBus=h-1;lastId=f->identifier;lastDlc=f->data_length_code;memcpy(last,f->data,8);++sent;return sendResult;}
int twai_transmit_v2(int h,const twai_message_t*f,int){++queuedAttempts;return parkBlocked?ESP_ERR_INVALID_STATE:recordTx(h,f);}
int p4_twai_transmit_restore_now_v2(int h,const twai_message_t*f){++directAttempts;return recordTx(h,f);}
int p4_twai_transmit_mux1_now_v2(int h,const twai_message_t*f){return recordTx(h,f);}
#define P4_R79_TIMING_GATE_REASON(...) ((void)0)
#define P4_CAN_DIAG_TX(...) ((void)0)
#define P4_R79_TIMING_TX_BEGIN(...) 0u
#define P4_CAN_DIAG_TX_BEGIN(...) 0u
#define P4_R79_TIMING_TX_END(token,...) ((void)(token))
#define P4_CAN_DIAG_TX_END(bus,token,...) ((void)(token))
'''
cpp=cpp.replace(marker,fakes+transport+'\n'+marker)
cpp=cpp.replace('int main(){','int regressionMain(){',1)
web=(root/'web_api.h').read_text(encoding='utf8')
def fn(sig):
 a=web.index(sig);i=web.index('{',a)+1;depth=1
 while depth:depth+=(web[i]=='{')-(web[i]=='}');i+=1
 return web[a:i]
cpp+=r'''
struct String:std::string{using std::string::string;};
std::map<std::string,uint32_t> fields;
struct JsonWriterArduino{JsonWriterArduino(String&){fields.clear();}void boolean(const char*k,bool v){fields[k]=v;}void u32(const char*k,uint32_t v){fields[k]=v;}void string(const char*,const char*){}void finish(){}};
struct {std::map<std::string,String>args;int status=0;bool hasArg(const char*k){return args.count(k);}String arg(const char*k){return args[k];}void send(int c,const char*,const String&){status=c;}}server;
bool httpBoolArg(const char*k,bool&out){if(!server.hasArg(k))return false;const auto v=server.arg(k);if(v!="0"&&v!="1")return false;out=v=="1";return true;}
'''
cpp+='void eapNrStatsAppend(JsonWriterArduino&){}\n'
for name in ['httpServiceSettingsStats','httpServiceSettingsRestore']:cpp+=fn('static void '+name+'(){')+'\n'
cpp+=r'''
int main(){
 assert(regressionMain()==0);
 for(bool yl:{false,true}){
  ylProfile=yl;route=yl?P4_BODY:P4_CHASSIS;activeVehicleProfile=yl?1:3;
  now=200;canTxBarrierState.epoch=4;parkBlocked=true;admission=true;sendResult=ESP_OK;
  assert(serviceSettingsSetRestore(false));
  uint8_t stock[8]={0xf5,0xff,0x55,0xaa,1,2,3,4};
  server.args={{"enabled","bad"}};httpServiceSettingsRestore();assert(server.status==400&&!chinaRestoreEnabled);
  server.args={{"enabled","1"}};writeOk=false;httpServiceSettingsRestore();assert(server.status==503&&!chinaRestoreEnabled);writeOk=true;
  held=true;httpServiceSettingsRestore();assert(server.status==503&&!chinaRestoreEnabled);held=false;
  httpServiceSettingsRestore();assert(server.status==200&&chinaRestoreEnabled&&fields["chinaRestore"]);
  int n=sent,d=directAttempts;
  chinaRestoreEcho(serviceRestoreBus(),0x331,8,stock,4,now);assert(sent==n+1&&directAttempts==d+1&&lastBus==serviceRestoreBus()&&lastId==0x331&&last[0]==0xdb);
  // Only a valid 0x331 echo from the dedicated source/route can bypass the block.
  CanFrame frame={};frame.can_id=0x331;frame.can_dlc=8;frame.bus=serviceRestoreBus();memcpy(frame.data,last,8);held=true;n=sent;
  assert(p4CanSendFrame(&frame)!=ESP_OK&&sent==n);
  auto bad=frame;bad.bus=P4_BODY;assert(p4CanSendFrame(&bad,P4_CAN_TX_SOURCE_TLSSC_RESTORE)!=ESP_OK&&sent==n);
  bad=frame;bad.data[0]&=0xc0;assert(p4CanSendFrame(&bad,P4_CAN_TX_SOURCE_TLSSC_RESTORE)!=ESP_OK&&sent==n);
  bad=frame;bad.can_id=0x346;bad.data[0]=0xa5;bad.data[1]=0xea;for(int i=4;i<8;i++)bad.data[i]=0;
  assert(p4CanSendFrame(&bad,P4_CAN_TX_SOURCE_TLSSC_RESTORE)!=ESP_OK&&sent==n);
  held=false;
  server.args={{"enabled","0"}};httpServiceSettingsRestore();assert(server.status==200&&!chinaRestoreEnabled);
  n=sent;chinaRestoreEcho(serviceRestoreBus(),0x331,8,stock,4,now);assert(sent==n);
 }
 // Retired dedicated source 0xf0 cannot bypass Park/Summon on any bus/profile.
 parkBlocked=true;held=true;
 for(bool yl:{false,true})for(uint8_t bus:{P4_BODY,P4_CHASSIS,P4_PARTY}){
  ylProfile=yl;CanFrame retired={};retired.bus=bus;retired.can_id=0x3fd;retired.can_dlc=8;retired.data[0]=1;retired.data[5]=128;
  int n=sent;assert(p4CanSendFrame(&retired,0xf0u)!=ESP_OK&&sent==n);
 }
 held=false;
 puts("PASS real Restore API/P4 admission: classic echo preserved, strict bool/persistence, scoped Park bypass, retired 0x346 rejected and retired source rejected");
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'service.cpp').write_text(cpp,encoding='utf8')
 subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-unused-variable','-Wno-unused-but-set-variable','-Wno-misleading-indentation','-fsanitize=address,undefined','-I',str(root),str(p/'service.cpp'),'-o',str(p/'service')],check=True)
 subprocess.run([str(p/'service')],check=True)

for file in ['service_settings.h','web_api.h','can_runtime.h']:
 text=(root/file).read_text(encoding='utf8')
 for retired in ['restoreMode2','restoreOnce','serviceRestoreInjectOnce','restore-mode2','restore-once']:
  assert retired not in text,(file,retired)
print('PASS retired restore features absent from production sources and routes')
