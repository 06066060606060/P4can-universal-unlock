"""Production native Park/Summon TX admission, queue cancellation without a base-R79 exception."""
import ast, pathlib, tempfile, subprocess, os
root=pathlib.Path(__file__).resolve().parents[1]
base=root/'tests/test_p4_twai_native_priority_host.py'
nodes=[]
for n in ast.parse(base.read_text()).body:
 if isinstance(n,ast.With):break
 nodes.append(n)
ns={'__file__':str(base)}
exec(compile(ast.Module(body=nodes,type_ignores=[]),str(base),'exec'),ns)
fixture=ns['fixture'].split('int main(void) {')[0]
fixture+=r'''
int main(void){
 for(int bus=0;bus<3;++bus){
  twai_obj_t d;twai_hal_context_t h;Queue q,r;init(&d,&h,&q,&r,bus);
  // Native FIFO plus priority backlog are retired on entering the block.
  assert(twai_transmit_v2(&d,&normal,0)==ESP_OK);
  assert(twai_transmit_v2(&d,&normal,0)==ESP_OK);
  assert(p4_twai_transmit_r79_v2(&d,&priority,&guard)==ESP_OK);
  assert(q.n==1&&d.tx_msg_count==3);
  p4_twai_set_park_tx_mode_v2(&d,1);
  assert(q.n==0&&!s_p4_priority[bus].pending&&d.tx_msg_count==1);
  unsigned loaded=h.n;
  assert(twai_transmit_v2(&d,&normal,100)==ESP_ERR_INVALID_STATE);
  assert(p4_twai_transmit_mux1_now_v2(&d,&priority)==ESP_ERR_INVALID_STATE);
  assert(p4_twai_transmit_r79_v2(&d,&priority,&guard)==ESP_ERR_INVALID_STATE);
  finish(&d);assert(h.n==loaded&&d.tx_msg_count==0);
  // Restore passes while injections are blocked, but ordinary 0x331 cannot bypass.
  twai_message_t restore={.identifier=0x331,.data_length_code=6,.data={0xDB,1,2,3,4,5}};
  assert(twai_transmit_v2(&d,&restore,0)==ESP_ERR_INVALID_STATE);
  assert(p4_twai_transmit_restore_now_v2(&d,&restore)==ESP_OK);assert(h.sent[h.n-1].header.id==0x331);finish(&d);
  restore.data_length_code=8;assert(p4_twai_transmit_restore_now_v2(&d,&restore)==ESP_OK);finish(&d);
  restore.data[0]=0;assert(p4_twai_transmit_restore_now_v2(&d,&restore)==ESP_ERR_INVALID_ARG);restore.data[0]=0x1B;
  restore.identifier=0x339;assert(p4_twai_transmit_restore_now_v2(&d,&restore)==ESP_ERR_INVALID_ARG);restore.identifier=0x331;
  restore.data_length_code=7;assert(p4_twai_transmit_restore_now_v2(&d,&restore)==ESP_ERR_INVALID_ARG);restore.data_length_code=8;
  restore.extd=true;assert(p4_twai_transmit_restore_now_v2(&d,&restore)==ESP_ERR_INVALID_ARG);restore.extd=false;
  assert(p4_twai_transmit_restore_now_v2(&d,&restore)==ESP_OK);
  assert(p4_twai_transmit_restore_now_v2(&d,&restore)==ESP_ERR_TIMEOUT&&q.n==0);finish(&d);
  // The retired 0x346 payload must no longer use the Restore exception.
  twai_message_t retired={.identifier=0x346,.data_length_code=8,.data={0xa5,0xea,0x55,0xaa,0,0,0,0}};
  for(int mode=0;mode<=2;++mode){
    p4_twai_set_park_tx_mode_v2(&d,mode);
    assert(p4_twai_transmit_restore_now_v2(&d,&retired)==ESP_ERR_INVALID_ARG);
  }
  // A MUX1 bit47 payload alone cannot bypass the block.
  twai_message_t mux1={.identifier=0x3fd,.data_length_code=8,.data={1,2,3,4,5,0x80,7,8}};
  p4_twai_set_park_tx_mode_v2(&d,1);
  assert(twai_transmit_v2(&d,&mux1,0)==ESP_ERR_INVALID_STATE);
  assert(p4_twai_transmit_mux1_now_v2(&d,&mux1)==ESP_ERR_INVALID_STATE);
  // Receive/decoding remains possible while every injection is blocked.
  irqRx(&d,rxFrame(0x118,0));twai_message_t rx;assert(twai_receive_v2(&d,&rx,0)==ESP_OK&&rx.identifier==0x118);
  // Retired mode2 is fail-closed: it cannot authorize guarded base R79.
  p4_twai_set_park_tx_mode_v2(&d,2);
  assert(d.park_tx_mode==1);
  assert(twai_transmit_v2(&d,&priority,0)==ESP_ERR_INVALID_STATE);
  assert(p4_twai_transmit_mux1_now_v2(&d,&priority)==ESP_ERR_INVALID_STATE);
  assert(p4_twai_transmit_r79_v2(&d,&priority,&guard)==ESP_ERR_INVALID_STATE);
  p4_twai_set_park_tx_mode_v2(&d,0);assert(q.n==0&&d.tx_msg_count==0);
  assert(twai_transmit_v2(&d,&normal,0)==ESP_OK);finish(&d);
 }
 puts("PASS all 3 controllers: block ordinary/priority, clear queued frames, keep RX, only scoped TLSSC Restore exception, revoke, resume without backlog");
}
'''
with tempfile.TemporaryDirectory() as td:
 t=pathlib.Path(td)
 (t/'esp_attr.h').write_text('#define IRAM_ATTR\n#define DRAM_ATTR\n')
 (t/'esp_timer.h').write_text('#include <stdint.h>\nint64_t esp_timer_get_time(void);\n')
 (t/'freertos').mkdir()
 (t/'freertos/FreeRTOS.h').write_text('#pragma once\ntypedef int portMUX_TYPE;\n#define portMUX_INITIALIZER_UNLOCKED 0\nvoid diagFakeEnter(void);void diagFakeExit(void);\n#define portENTER_CRITICAL(p) ((void)(p),diagFakeEnter())\n#define portEXIT_CRITICAL(p) ((void)(p),diagFakeExit())\n#define portENTER_CRITICAL_ISR portENTER_CRITICAL\n#define portEXIT_CRITICAL_ISR portEXIT_CRITICAL\n')
 (t/'freertos/portmacro.h').write_text('#include "FreeRTOS.h"\n')
 (t/'native.c').write_text(fixture)
 subprocess.run([os.environ.get('CC','gcc'),'-std=c11','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-misleading-indentation','-I',str(t),'-I',str(root),str(root/'p4_twai_diag.c'),str(t/'native.c'),'-o',str(t/'test')],check=True)
 subprocess.run([str(t/'test')],check=True)

# Exercise the actual shared application policy, not a copied truth table.
transport=(root/'p4_can.h').read_text(encoding='utf8')
a=transport.index('// Latest valid real gear');z=transport.index('static volatile bool p4CanOnline',a)
policy=transport[a:z]
cpp='#include <cassert>\n#include <cstdint>\nstatic constexpr uint8_t P4_CAN_COUNT=3,P4_CHASSIS=1,P4_PARTY=2;\nstatic bool activeProfileIsYl(){return false;}\nstatic int storage[3],*p4CanHandles[3]={&storage[0],&storage[1],&storage[2]};\nstatic void p4_twai_set_park_tx_mode_v2(int *h,uint8_t mode){*h=mode;}\n'+policy+r'''
int main(){
 for(bool enabled:{false,true})for(bool parked:{false,true})for(bool summon:{false,true}){
  p4CanSetParkTxSettings(enabled);p4CanObserveParkGear(parked);p4CanObserveParkSummon(summon);
  int expected=enabled&&(parked||summon)?1:0;
  for(int mode:storage)assert(mode==expected);
  assert(p4CanParkTxBlocked()==(expected!=0));assert(p4CanParkBlocksR79()==(expected==1));
 }
 p4CanSetParkTxSettings(true);p4CanObserveParkGear(true);p4CanObserveParkSummon(false);assert(p4CanParkTxBlocked());
 // Without another real gear observation, Park stays latched (no stale-data release).
 p4CanPublishParkTxPolicy();assert(p4CanParkTxBlocked());p4CanObserveParkGear(false);assert(!p4CanParkTxBlocked());
 p4CanObserveParkSummon(true);assert(p4CanParkTxBlocked());p4CanObserveParkSummon(false);assert(!p4CanParkTxBlocked());
}
'''
with tempfile.TemporaryDirectory() as td:
 t=pathlib.Path(td);(t/'policy.cpp').write_text('#include <initializer_list>\n'+cpp)
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-unused-function','-I',str(root),str(t/'policy.cpp'),'-o',str(t/'policy')],check=True)
 subprocess.run([str(t/'policy')],check=True)
print('PASS actual Park OR Summon policy: all combinations, no base-R79 exception, settings OFF, gear latch, resume')
