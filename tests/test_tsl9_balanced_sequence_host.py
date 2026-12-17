"""TSL9 warning-clear regression: actual scheduler and runtime policy binding."""
from pathlib import Path
import os, subprocess, tempfile
ROOT = Path(__file__).resolve().parents[1]
CPP = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include "tsl9_input_scheduler_pure.h"
static Tsl9InputInputsPure inputs(uint8_t mode, uint8_t pattern=0) {
  Tsl9InputInputsPure in={};
  in.nowMs=10000;in.enabled=in.warningActive=in.txAllowed=in.templateFresh=true;
  in.mode=mode;in.sequencePattern=pattern;in.completeSequenceOnWarningClear=true;
  return in;
}
int main(){
  for(uint8_t mode=0;mode<2;++mode)for(uint8_t pattern=0;pattern<2;++pattern){
    const uint8_t length=pattern==0?4:2;
    for(uint8_t clear=1;clear<length;++clear){
      Tsl9InputSchedulerPure scheduler;auto in=inputs(mode,pattern);int sum=0;
      for(uint8_t step=0;step<length;++step){
        in.nowMs=10000+step*100;in.warningActive=step<clear;
        auto command=scheduler.service(in);
        assert(command.kind==TSL9_INPUT_COMMAND_STEP_PURE&&command.step==step);
        const int8_t expected=pattern==0?(step==0?1:step==2?-1:0):(step==0?1:-1);
        const int8_t tick=mode==0?command.leftTick:command.rightTick;
        assert(tick==expected);sum+=tick;
        uint8_t data[8]={0x81,0xa5,0xc0,0x80,0x55,0x66,0xff,0x77};
        tsl9InputApplyCommandPure(command,data);
        assert(tsl9InputDecodeSignedSixBitPure(data[mode==0?2:3])==expected);
        assert((data[mode==0?2:3]&0xc0)==(mode==0?0xc0:0x80));
        assert(data[0]==0x81&&data[1]==0xa5&&data[4]==0x55&&data[5]==0x66&&data[7]==0x77);
        scheduler.onCommandResult(command,true,in.nowMs,0);
      }
      assert(sum==0&&scheduler.snapshot(in.nowMs).successCount==1);
      in.nowMs+=5000;assert(scheduler.service(in).kind==TSL9_INPUT_COMMAND_NONE_PURE);
    }
    // Warning completion cannot override AP/config disable, CAN denial,
    // stale stock, physical wheel activity, config quiesce or a TX failure.
    for(uint8_t stop=0;stop<7;++stop){
      Tsl9InputSchedulerPure scheduler;auto in=inputs(mode,pattern);
      auto command=scheduler.service(in);
      if(stop==6){auto cleanup=scheduler.onCommandResult(command,false,in.nowMs,0);
        assert(cleanup.kind==TSL9_INPUT_COMMAND_CENTER_PURE&&!scheduler.snapshot(in.nowMs).active);continue;}
      scheduler.onCommandResult(command,true,in.nowMs,0);in.nowMs+=100;in.warningActive=false;
      if(stop==0)in.enabled=false;
      if(stop==1)in.txAllowed=false;
      if(stop==2)in.templateFresh=false;
      if(stop==3)scheduler.observeManualTicks(1,0,in.nowMs);
      if(stop==4)scheduler.requestConfigQuiesce(TSL9_INPUT_FAILURE_MODE_CHANGED_PURE,in.nowMs);
      if(stop==5)in.mode=1-mode;
      command=scheduler.service(in);
      assert(command.kind!=TSL9_INPUT_COMMAND_STEP_PURE);
      assert(command.leftTick==0&&command.rightTick==0&&!scheduler.snapshot(in.nowMs).active);
    }
  }
  // Opt-out retains the old cancellation policy for other scheduler users.
  Tsl9InputSchedulerPure legacy;auto in=inputs(0);in.completeSequenceOnWarningClear=false;
  auto c=legacy.service(in);legacy.onCommandResult(c,true,in.nowMs,0);
  in.nowMs+=100;in.warningActive=false;assert(legacy.service(in).kind==TSL9_INPUT_COMMAND_CENTER_PURE);
  puts("PASS volume/speed +/- payloads, warning-clear positions, cadence, no repeat, and stop priorities");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    source=Path(tmp)/'tsl9.cpp';binary=Path(tmp)/'tsl9'
    source.write_text(CPP,encoding='utf8')
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(ROOT),str(source),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
logic=(ROOT/'vehicle_logic.h').read_text(encoding='utf8')
a=logic.index('static Tsl9InputInputsPure tsl9InputInputsSnapshot');b=logic.index('static bool tsl9InputSendCanA',a)
assert 'in.completeSequenceOnWarningClear = tsl9Selected;' in logic[a:b]
assert 'in.warningEdgeOnly = torqueSelected;' in logic[a:b]
assert '&& apActive;' in logic[a:b]
print('PASS actual runtime binds completion only to TSL9 and retains AP gate / Torque policy')
