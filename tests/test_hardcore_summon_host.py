"""Actual HardCore echo policy/API/runtime and native idle-slot exception; no firmware build."""
from pathlib import Path
import ast,os,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
# Reuse deterministic native scheduling fixture, retaining production functions.
base=root/'tests/test_p4_twai_native_priority_host.py';nodes=[]
for node in ast.parse(base.read_text(encoding='utf8')).body:
 if isinstance(node,ast.With):break
 nodes.append(node)
ns={'__file__':str(base)};exec(compile(ast.Module(body=nodes,type_ignores=[]),str(base),'exec'),ns)
fixture=ns['fixture'].split('int main(void) {')[0]+r'''
int main(void){
 for(int bus=0;bus<3;++bus){
  twai_obj_t d;twai_hal_context_t h;Queue q,r;init(&d,&h,&q,&r,bus);p4_twai_set_park_tx_mode_v2(&d,1);
  twai_message_t stock={.identifier=0x3fd,.data_length_code=8,.data={1,0x11,0x22,0,0x44,0x35,0x66,0x77}},out=stock;out.data[5]|=0x80;
  assert(twai_transmit_v2(&d,&out,0)==ESP_ERR_INVALID_STATE);
  assert(p4_twai_transmit_hardcore_echo_now_v2(&d,&stock,&out)==ESP_OK);assert(q.n==0&&h.n==1&&h.sent[0].data[5]==0xb5);
  assert(p4_twai_transmit_hardcore_echo_now_v2(&d,&stock,&out)==ESP_ERR_TIMEOUT&&q.n==0);finish(&d);
  for(unsigned bit=0;bit<64;bit++)if(bit!=47){twai_message_t bad=out;bad.data[bit/8]^=1u<<(bit%8);assert(p4_twai_transmit_hardcore_echo_now_v2(&d,&stock,&bad)==ESP_ERR_INVALID_ARG);}
  for(int why=0;why<5;why++){twai_message_t bad=stock;if(why==0)bad.identifier++;if(why==1)bad.extd=true;if(why==2)bad.rtr=true;if(why==3)bad.data_length_code=7;if(why==4)bad.data[0]=2;assert(p4_twai_transmit_hardcore_echo_now_v2(&d,&bad,&out)==ESP_ERR_INVALID_ARG);}
  d.mode=TWAI_MODE_LISTEN_ONLY;assert(p4_twai_transmit_hardcore_echo_now_v2(&d,&stock,&out)==ESP_ERR_NOT_SUPPORTED);d.mode=TWAI_MODE_NORMAL;
  d.state=TWAI_STATE_STOPPED;assert(p4_twai_transmit_hardcore_echo_now_v2(&d,&stock,&out)==ESP_ERR_INVALID_STATE);d.state=TWAI_STATE_RUNNING;
  stock.data[5]|=0x80;out=stock;assert(p4_twai_transmit_hardcore_echo_now_v2(&d,&stock,&out)==ESP_OK);finish(&d);
 }
 puts("PASS native bit47-only exception: all controllers, block bypass, immutable 63 bits, busy no-queue, flags/DLC/mux, listen-only and stopped guards");
}
'''
with tempfile.TemporaryDirectory() as td:
 t=Path(td);(t/'esp_timer.h').write_text('#include <stdint.h>\nint64_t esp_timer_get_time(void);\n');(t/'esp_attr.h').write_text('#define IRAM_ATTR\n#define DRAM_ATTR\n');(t/'freertos').mkdir();(t/'freertos/FreeRTOS.h').write_text('#pragma once\ntypedef int portMUX_TYPE;\n#define portMUX_INITIALIZER_UNLOCKED 0\nvoid diagFakeEnter(void); void diagFakeExit(void);\n#define portENTER_CRITICAL(p) ((void)(p),diagFakeEnter())\n#define portEXIT_CRITICAL(p) ((void)(p),diagFakeExit())\n#define portENTER_CRITICAL_ISR portENTER_CRITICAL\n#define portEXIT_CRITICAL_ISR portEXIT_CRITICAL\n');(t/'freertos/portmacro.h').write_text('#include "FreeRTOS.h"\n');(t/'native.c').write_text(fixture)
 subprocess.run(['cc','-std=c11','-Wno-unused-function','-I',str(t),'-I',str(root),str(root/'p4_twai_diag.c'),str(t/'native.c'),'-o',str(t/'native')],check=True);subprocess.run([str(t/'native')],check=True)
# Exercise production settings/API and RX producer independently of hardware.
can=(root/'p4_can.h').read_text(encoding='utf8');helpers=can[can.index('#include "hardcore_summon_pure.h"'):can.index('static volatile uint8_t p4ParkTxMode')]
web=(root/'web_api.h').read_text(encoding='utf8');api=web[web.index('static void httpHardcoreEchoStats()'):web.index('static void httpR79Stats()')]
code=r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <map>
#include <vector>
#include <cstdio>
using String=std::string;using portMUX_TYPE=int;using esp_err_t=int;
constexpr int ESP_OK=0,ESP_FAIL=-1,pdTRUE=1,portMAX_DELAY=-1,CAN_SUP_HARD_MANUAL=1,CAN_REC_MANUAL=2;
constexpr uint8_t P4_CHASSIS=1,P4_PARTY=2;
bool yl=false;bool activeProfileIsYl(){return yl;}
'''+helpers+r'''
int canTxBarrierMutex=1;bool held=false,busy=false,passive=false,canTxAdministrativeHold=false,writeOk=true,openOk=true;uint32_t now=100,r79ApGateGeneration=1;unsigned restarts=0,writes=0;
struct{uint32_t epoch=3;}canTxBarrierState;
uint32_t millis(){return now;}bool canUsbPassive(){return passive;}
int xSemaphoreTake(int,int){if(held||busy)return 0;held=true;return pdTRUE;}void xSemaphoreGive(int){assert(held);held=false;}
void requestCanSubsystemRestart(uint8_t,uint8_t){restarts++;}
std::map<std::string,uint32_t> nvs;
struct Preferences{bool begin(const char*ns,bool){assert(std::string(ns)=="r79");return openOk;}uint32_t getUInt(const char*k,uint32_t d){return nvs.count(k)?nvs[k]:d;}size_t putUInt(const char*k,uint32_t v){assert(!held);writes++;if(!writeOk)return 0;nvs[k]=v;return 4;}void end(){}};
struct CanFrame{uint32_t can_id=0;uint8_t can_dlc=0,data[8]={},bus=0xff;};std::vector<CanFrame> sent;
int p4CanSendHardcoreEcho(const CanFrame&stock,const CanFrame&out){assert(held&&hcEchoOwns(out.bus)&&stock.bus==out.bus&&hcEchoPairPure(stock.data,out.data));sent.push_back(out);return ESP_OK;}
struct JsonWriterArduino{JsonWriterArduino(String&){}void boolean(const char*,bool){}void u32(const char*,uint32_t){}void finish(){}};
#include "hardcore_summon.h"
struct{std::map<std::string,String>values;int status=0;int args(){return values.size();}String arg(const char*k){return values[k];}void send(int s,const char*,const String&){status=s;}}server;
bool httpBoolArg(const char*k,bool&v){if(!server.values.count(k))return false;const auto s=server.arg(k);if(s!="0"&&s!="1")return false;v=s=="1";return true;}
'''+api+r'''
int main(){
 p4ParkTxEnabled=true;assert(p4ParkTxEnabled);hcEchoLoad();assert(hcEchoConfigSnapshot()==0x100u);
 for(uint32_t flags=0;flags<4;flags++)for(uint32_t mask=1;mask<=3;mask++)for(bool park:{false,true})for(bool summon:{false,true}){
  hcEchoSettings=(mask<<8)|flags;p4ParkGear=park;p4ParkSummoning=summon;
  for(uint8_t bus:{0u,1u,2u}){
   const bool expected=hcEchoStatePure(hcEchoSettings,park,summon)&&((bus==1&&(mask&1))||(bus==2&&(mask&2)));
   uint8_t data[8]={1,0x12,0x34,0,0x56,0x19,0x78,0x9a};const auto before=sent.size();
   assert(hcEchoObserve(bus,0x3fd,8,false,false,data,3,now)==expected);assert(sent.size()==before+expected);
   if(expected){assert(sent.back().bus==bus&&sent.back().data[5]==0x99&&sent.back().data[2]==0x34);}
  }
 }
 hcEchoSettings=0x301;p4ParkGear=true;p4ParkSummoning=false;uint8_t data[8]={1};
 for(int why=0;why<8;why++){passive=why==0;canTxAdministrativeHold=why==1;busy=why==2;const auto n=sent.size();hcEchoObserve(1,why==3?0x3ee:0x3fd,why==4?7:8,why==5,false,data,why==6?2:3,why==7?now-101:now);assert(sent.size()==n);}passive=canTxAdministrativeHold=busy=false;
 server.values={{"parkSummon","1"},{"summonOnly","0"},{"busMask","2"}};httpHardcoreEchoUpdate();assert(server.status==200&&hcEchoSettings==0x201);hcEchoSettings=0x100;hcEchoLoad();assert(hcEchoSettings==0x201);
 writeOk=false;server.values["busMask"]="3";httpHardcoreEchoUpdate();assert(server.status==503&&hcEchoSettings==0x201);writeOk=true;
 for(const char*bad:{"0","4","-1","true",""}){server.values["busMask"]=bad;httpHardcoreEchoUpdate();assert(server.status==400&&hcEchoSettings==0x201);}
 yl=true;const auto prior=restarts;assert(hcEchoSave(0x101)&&restarts==prior+1&&hcEchoYlChassisEnabled());assert(hcEchoSave(0x100)&&restarts==prior+2&&!hcEchoYlChassisEnabled());
 puts("PASS actual HC policy/runtime/API: all toggles/states/buses, bit preservation, no stale/passive/admin/epoch sends, saved reboot, validation, failure preservation and YL mode transitions");
}
'''
with tempfile.TemporaryDirectory() as td:
 t=Path(td);(t/'runtime.cpp').write_text(code);subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-unused-function','-I',str(root),str(t/'runtime.cpp'),'-o',str(t/'runtime')],check=True);subprocess.run([str(t/'runtime')],check=True)
