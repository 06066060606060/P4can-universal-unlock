"""Differential v3.29.3/restored FIFO recovery on the actual native driver."""
import ast, os, re, subprocess, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def fixture(path):
 tree=ast.parse(path.read_text()); nodes=[]
 for n in tree.body:
  if isinstance(n,ast.With): break
  nodes.append(n)
 scope={'__file__':str(path),'__name__':'fixture'}
 exec(compile(ast.Module(body=nodes,type_ignores=[]),str(path),'exec'),scope)
 return scope['fixture']
def fn(s,n):
 a=list(re.finditer(r'^static [^\n]*\b'+n+r'\(',s,re.M))[-1].start()
 return s[a:s.index('\n}',a)+2]
native=fixture(ROOT/'tests/test_p4_twai_native_priority_host.py').split('int main(void) {')[0]
native=re.sub(r'\.config\.retry_cnt = ([^,]+),\s*\.config\.loopback = ([^,]+),',r'.config = {.retry_cnt = \1, .loopback = \2},',native)
native=native.replace('bool extd,rtr,ss,self,dlc_non_comp; }','bool extd,rtr,ss,self,dlc_non_comp; uint32_t flags; }')
for d in ('void diagFakeEnter(void)','void diagFakeExit(void)','int64_t esp_timer_get_time(void)'):
 native=native.replace(d,'extern "C" '+d)
names=('r79ApGateTransmitGuarded','r79LabDirectTwaiTransmit','r79LabDirectTwaiTransmitGuarded','r79Mode1PostMux2GenerationCurrent','r79ImmediateClearTransmitQueueGuarded','r79Mode1PostMux2ClearTransmitQueueGuarded','r79RetryCancel','r79RetrySchedule','r79LabTransmitOnce','r79LabTransmitShadow','r79LabRetryTick','r79FixedFastEcho','r79FixedObserveStock','r79FixedTick')
source=(ROOT/'vehicle_logic.h').read_text()
production='\n'.join(fn(source,n) for n in names)
reference=(ROOT/'tests/fixtures/r79_v3293_transport.h').read_text()
adapter=fn((ROOT/'p4_can.h').read_text(),'p4CanSendB')
app=r"""
#include <initializer_list>
#include "r79_fixed_policy_pure.h"
#include "summon_state_pure.h"
constexpr uint8_t P4_BODY=0,P4_CHASSIS=1,VISION_CONTROL_CHASSIS_PURE=0;
constexpr uint8_t R79LAB_TX_NONE=0,R79LAB_TX_IMMEDIATE=1,R79LAB_TX_RETRY=2,R79LAB_TX_PERIODIC=3,R79_TX_STATE_ACTIVE=1;
#define pdMS_TO_TICKS(ms) (ms)
#define P4_R79_TIMING_GATE_REASON(...) ((void)0)
#define P4_CAN_DIAG_TX(...) ((void)0)
#define P4_R79_TIMING_TX_BEGIN(...) 0
#define P4_CAN_DIAG_TX_BEGIN(...) 0
#define P4_R79_TIMING_TX_END(...) ((void)0)
#define P4_CAN_DIAG_TX_END(...) ((void)0)
static twai_handle_t p4CanHandles[3];
static unsigned p4CanTxAccepted[3],p4CanTxRejected[3];
static bool p4CanOnline[3]={true,true,true},allRunning=true,parkBlocked=false;
static bool p4CanParkTxBlocked(){return parkBlocked;}
static bool p4CanAllRunning(){return allRunning;}
static bool activeProfileIsYl(){return false;}
static uint8_t p4CanBusB(){return 0;} static uint8_t p4CanBusA(){return 2;}
static int barrier=1,*canTxBarrierMutex=&barrier,r79LabMux=0;
static bool barrierLocked=false,barrierAvailable=true,canTxAdministrativeHold=false,twaiReady=true,gate=true;
static uint8_t priorityState=SUMMON_PRIORITY_ACTIVE;
static uint32_t r79ApGateGeneration=8,r79Mode1PostMux2Generation=8,r79LabLastTxMs=0,r79LastRetryMs=0;
static uint8_t r79Bit18Policy=0,r79Mode1TxWaitMode=1;
static bool r79Mode1ReinjectEnabled=true,r79LabStockValid=true;
static uint16_t r79Mode1DelayMs=150;
static uint8_t r79LabLastStockRaw[8]={1,0,12,0,0,0,0,42};
static R79FixedQuietStatePure r79FixedQuietState={};
static bool r79RetryPending=false;
static uint8_t r79RetryIndex=0,r79RetryOriginKind=0;
static uint32_t r79RetryDueMs=0,r79RetryGeneration=0,r79RetryScheduled=0,r79RetryTxOk=0,r79RetryTxFail=0,r79RetryExhausted=0;
static uint32_t r79EmergencyQueueFlushCount=0,r79FlushTriggeredRetryOk=0,r79FlushTriggeredRetryFail=0;
static uint32_t r79QuietGuardSkip=0,r79QuietArmCount=0,r79QuietFireCount=0;
static uint32_t r79FastEchoAttempts=0,r79FastEchoTxOk=0,r79FastEchoTxFail=0;
static int xSemaphoreTake(int*,unsigned){if(!barrierAvailable)return 0;assert(!barrierLocked);barrierLocked=true;return pdTRUE;}
static void xSemaphoreGive(int*){assert(barrierLocked);barrierLocked=false;}
static uint32_t millis(){return nowMs;}
static uint32_t r79ApGateGenerationSnapshot(){return r79ApGateGeneration;}
static uint32_t canTxCancellationGenerationSnapshot(const volatile uint32_t*g){return *g;}
static bool r79FastReactiveGateOpen(){return gate&&!canTxAdministrativeHold&&twaiReady;}
static uint8_t summonPriorityStateSnapshot(uint32_t){return priorityState;}
static uint8_t readMuxID(const uint8_t*d){return d[0]&7;} static bool r79Hw3Active(){return false;}
static void r79DmsApplyFinal(uint8_t*){} static bool visionControlApplyFinal(uint8_t*,int){return false;}
static void visionControlRecordTx(bool,int,bool){} static void canBTraceRecordTx(const twai_message_t*,esp_err_t){}
static bool ulcSnoozeApplyFinal(uint8_t*,uint32_t&){return false;} static void ulcSnoozeRecordFinal(bool,uint32_t,int){}
struct R79RuntimeStatus{int state;};
static R79RuntimeStatus r79RuntimeStatusSnapshot(uint32_t){return {r79FastReactiveGateOpen()?R79_TX_STATE_ACTIVE:0};}
static void r79LabRecordTxResult(bool,const twai_message_t&,uint8_t){}
static void r79FastReactiveRecordTxState(esp_err_t e,uint32_t n){if(e==ESP_OK)r79LabLastTxMs=n;}
static bool r79CopyLatestStock(uint8_t*d){memcpy(d,r79LabLastStockRaw,8);return r79LabStockValid;}
"""
main=r"""
static twai_obj_t d;static twai_hal_context_t h;static Queue q,r;
static twai_message_t stock(){twai_message_t f={};f.identifier=0x3FD;f.data_length_code=8;memcpy(f.data,r79LabLastStockRaw,8);return f;}
static void reset(unsigned cap=2){
 init(&d,&h,&q,&r,0);p4CanHandles[0]=checkpointDriver=&d;q.cap=cap;nowMs=ticks=1000;
 barrierAvailable=gate=twaiReady=allRunning=r79LabStockValid=true;parkBlocked=canTxAdministrativeHold=barrierLocked=false;
 priorityState=SUMMON_PRIORITY_ACTIVE;r79ApGateGeneration=r79Mode1PostMux2Generation=8;
 r79Mode1TxWaitMode=1;r79FixedQuietState={};r79RetryCancel();
 r79EmergencyQueueFlushCount=r79FlushTriggeredRetryOk=r79FlushTriggeredRetryFail=0;
 r79LabLastStockRaw[7]=42;delayHook=nullptr;
}
static void fill(){assert(twai_transmit_v2(&d,&normal,0)==ESP_OK);for(unsigned i=0;i<q.cap;i++)assert(twai_transmit_v2(&d,&normal,0)==ESP_OK);}
static void newMuxDuringWait(){delayHook=nullptr;irqRx(&d,rxFrame(0x3FD,1));}
int main(){
 for(uint8_t p:{SUMMON_PRIORITY_READY,SUMMON_PRIORITY_ACTIVE}){
  reset();priorityState=p;fill();unsigned n=h.n;assert(r79FixedFastEcho(stock()));
  assert(r79EmergencyQueueFlushCount==1&&r79FlushTriggeredRetryOk==1);
  assert(h.n==n&&q.n==1&&d.tx_msg_count==2&&!s_p4_priority[0].pending&&!r79RetryPending);
  finish(&d);assert(h.sent[h.n-1].header.id==0x3FD);
  assert(!(h.sent[h.n-1].data[2]&8)&&(h.sent[h.n-1].data[5]&128));finish(&d);assert(d.tx_msg_count==0);
 }
 for(uint8_t p:{SUMMON_PRIORITY_NORMAL,SUMMON_PRIORITY_PARK_STANDBY}){
  reset();priorityState=p;fill();assert(r79FixedFastEcho(stock()));assert(q.n==2&&!r79RetryPending&&r79EmergencyQueueFlushCount==0);
 }
 reset();fill();delayHook=newMuxDuringWait;assert(r79FixedFastEcho(stock()));
 assert(r.n==1&&r79EmergencyQueueFlushCount==1&&q.n==1);
 reset();assert(twai_transmit_v2(&d,&normal,0)==ESP_OK);assert(r79FixedFastEcho(stock()));
 ++r79ApGateGeneration;gate=false;finish(&d);assert(h.sent[h.n-1].header.id==0x3FD);finish(&d);
 reset(0);fill();assert(r79FixedFastEcho(stock()));assert(r79RetryPending&&r79RetryDueMs==1009);
 for(unsigned i=0;i<3;i++){unsigned due=r79RetryDueMs;nowMs=ticks=due;r79LabRetryTick();if(i<2)assert(r79RetryPending);}
 assert(!r79RetryPending&&r79RetryExhausted>0);
 reset(0);fill();r79FixedFastEcho(stock());nowMs=ticks=r79RetryDueMs;
 finish(&d);r79LabLastStockRaw[7]=99;r79LabRetryTick();assert(!r79RetryPending&&h.sent[h.n-1].data[7]==99);
 reset(0);fill();r79FixedFastEcho(stock());auto first=r79RetryDueMs;nowMs+=1;ticks=nowMs;
 r79FixedFastEcho(stock());assert(r79RetryDueMs>first&&r79RetryIndex==0);
 reset();gate=false;assert(!r79FixedFastEcho(stock())&&h.n==0);
 reset();++r79ApGateGeneration;assert(!r79ImmediateClearTransmitQueueGuarded(8));
 reset();canTxAdministrativeHold=true;assert(!r79ImmediateClearTransmitQueueGuarded(8));
 reset();barrierAvailable=false;assert(r79FixedFastEcho(stock())&&!r79RetryPending&&h.n==0);
 reset();parkBlocked=true;assert(r79FixedFastEcho(stock())&&h.n==0&&!r79RetryPending);
 reset();r79FixedObserveStock(2,1000);nowMs=1149;r79FixedTick();assert(h.n==0);
 nowMs=1150;r79FixedTick();assert(h.n==1&&h.sent[0].header.id==0x3FD);
 reset();r79FixedObserveStock(2,1000);r79FixedObserveStock(1,1100);nowMs=1150;r79FixedTick();assert(h.n==0);
 reset();r79FixedObserveStock(2,1000);nowMs=1341;r79FixedTick();assert(h.n==0);
 reset();nowMs=UINT32_MAX-2;r79RetrySchedule(R79LAB_TX_IMMEDIATE,nowMs,8);
 assert(r79RetryDueMs==2);nowMs=2;r79LabRetryTick();assert(h.n==1&&!r79RetryPending);
 puts("PASS legacy FIFO: Summon purge, active TX retained, RX arrival, admitted-frame authorization change, bounded/latest-stock retries, quiet deadlines, cancellation and rollover");
}
"""
with tempfile.TemporaryDirectory(prefix='p4-r79-legacy-') as td:
 w=Path(td);(w/'freertos').mkdir()
 (w/'esp_attr.h').write_text('#define IRAM_ATTR\n#define DRAM_ATTR\n')
 (w/'esp_timer.h').write_text('#include <stdint.h>\nint64_t esp_timer_get_time(void);\n')
 (w/'freertos/FreeRTOS.h').write_text('#pragma once\ntypedef int portMUX_TYPE;\n#define portMUX_INITIALIZER_UNLOCKED 0\nvoid diagFakeEnter(void);void diagFakeExit(void);\n#define portENTER_CRITICAL(p) ((void)(p),diagFakeEnter())\n#define portEXIT_CRITICAL(p) ((void)(p),diagFakeExit())\n#define portENTER_CRITICAL_ISR portENTER_CRITICAL\n#define portEXIT_CRITICAL_ISR portEXIT_CRITICAL\n')
 (w/'freertos/portmacro.h').write_text('#include "FreeRTOS.h"\n')
 inc=['-I',str(w),'-I',str(ROOT)]
 subprocess.run([os.environ.get('CC','/usr/bin/cc'),'-std=c11',*inc,'-c',str(ROOT/'p4_twai_diag.c'),'-o',str(w/'diag.o')],check=True)
 results=[]
 for label,functions in [('v3.29.3',reference),('restored',production)]:
  (w/'audit.cpp').write_text(native+app+adapter+functions+main)
  subprocess.run([os.environ.get('CXX','/usr/bin/g++'),'-std=c++17','-Wno-c99-designator','-Wno-reorder-init-list',*inc,str(w/'audit.cpp'),str(w/'diag.o'),'-o',str(w/'audit')],check=True)
  out=subprocess.run([str(w/'audit')],check=True,capture_output=True,text=True).stdout
  results.append(out);print(label+': '+out.strip())
 assert results[0]==results[1]
print('PASS: identical old/restored scenarios through actual FIFO driver and IRQ dispatch')
