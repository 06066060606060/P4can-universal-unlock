#pragma once
static portMUX_TYPE serviceSettingsMux=portMUX_INITIALIZER_UNLOCKED;
static constexpr uint8_t CHINA_RESTORE_MODE_0X1B=0u;
static constexpr uint8_t CHINA_RESTORE_MODE_0X12=1u;
static constexpr uint8_t CHINA_RESTORE_MODE_LOW3_3=2u;
static constexpr uint8_t CHINA_RESTORE_MODE_LOW3_2=3u;
static constexpr uint8_t CHINA_RESTORE_MODE_MAX=3u;
static constexpr uint8_t CHINA_RESTORE_RAW_LOG_CAP=64u;
struct ChinaRestoreRawEntry{
  uint32_t ms;
  uint8_t data[6];
};
static bool chinaRestoreEnabled=false;
static uint8_t chinaRestoreMode=CHINA_RESTORE_MODE_0X1B;
static bool chinaRestoreBurst=false;
static uint32_t chinaRestoreTxOk=0,chinaRestoreTxFail=0;
static uint32_t chinaRestoreRxCount=0;
static bool chinaRestoreLastRawValid=false;
static uint32_t chinaRestoreLastRawMs=0,chinaRestoreLastBurstTxMs=0;
static uint8_t chinaRestoreLastRaw[6]={};
static uint8_t chinaRestoreLastTx[6]={};
static ChinaRestoreRawEntry chinaRestoreRawLog[CHINA_RESTORE_RAW_LOG_CAP]={};
static uint8_t chinaRestoreRawHead=0,chinaRestoreRawCount=0;
static inline uint8_t chinaRestoreApplyModeByte0(uint8_t orig,uint8_t mode){
  switch(mode){
    case CHINA_RESTORE_MODE_0X12:   return (orig&0xC0u)|0x12u;
    case CHINA_RESTORE_MODE_LOW3_3: return (orig&0xF8u)|0x03u;
    case CHINA_RESTORE_MODE_LOW3_2: return (orig&0xF8u)|0x02u;
    default:                        return (orig&0xC0u)|0x1Bu;
  }
}
static void serviceSettingsLoad(){
  Preferences p;
  if(p.begin("features",true)){
    chinaRestoreEnabled=p.getBool("chinaRestore",false);
    const uint32_t m=p.getUInt("crMode",CHINA_RESTORE_MODE_0X1B);
    chinaRestoreMode=(m<=CHINA_RESTORE_MODE_MAX)?(uint8_t)m:CHINA_RESTORE_MODE_0X1B;
    chinaRestoreBurst=p.getUInt("crBurst",0u)!=0u;
    p.end();
  }
}
static bool serviceSettingsSetConfig(bool enabled,uint8_t mode,bool burst){
  if(mode>CHINA_RESTORE_MODE_MAX)return false;
  if(!canTxBarrierMutex||xSemaphoreTake(canTxBarrierMutex,pdMS_TO_TICKS(100))!=pdTRUE)return false;
  Preferences p;bool saved=false;
  if(p.begin("features",false)){
    const bool ok1=p.putBool("chinaRestore",enabled)==sizeof(bool);
    const bool ok2=p.putUInt("crMode",mode)==sizeof(uint32_t);
    const bool ok3=p.putUInt("crBurst",burst?1u:0u)==sizeof(uint32_t);
    saved=ok1&&ok2&&ok3;
    p.end();
  }
  if(saved){
    portENTER_CRITICAL(&serviceSettingsMux);
    chinaRestoreEnabled=enabled;
    chinaRestoreMode=mode;
    chinaRestoreBurst=burst;
    portEXIT_CRITICAL(&serviceSettingsMux);
  }
  xSemaphoreGive(canTxBarrierMutex);return saved;
}
static bool serviceSettingsSetConfig(bool enabled,uint8_t mode){
  portENTER_CRITICAL(&serviceSettingsMux);
  const bool burst=chinaRestoreBurst;
  portEXIT_CRITICAL(&serviceSettingsMux);
  return serviceSettingsSetConfig(enabled,mode,burst);
}
static bool serviceSettingsSetRestore(bool enabled){
  portENTER_CRITICAL(&serviceSettingsMux);
  const uint8_t mode=chinaRestoreMode;
  portEXIT_CRITICAL(&serviceSettingsMux);
  return serviceSettingsSetConfig(enabled,mode);
}
// One enqueue attempt per explicit click; no saved entry request or retry.
static esp_err_t serviceSettingsEnter(){
  const uint32_t epoch=canTxEpochSnapshot();
  if(!canTxBarrierMutex||xSemaphoreTake(canTxBarrierMutex,pdMS_TO_TICKS(100))!=pdTRUE)return ESP_ERR_INVALID_STATE;
  esp_err_t err=ESP_ERR_INVALID_STATE;
  if(!canTxAdministrativeHold&&!canUsbPassive()&&p4CanAllRunning()&&epoch!=0u&&epoch==canTxBarrierState.epoch&&(p4CanBusB()!=P4_BODY||twaiNonSummonAdmissionOpen())){
    CanFrame out;out.bus=P4_BODY;out.can_id=0x339u;out.can_dlc=8;memset(out.data,0,sizeof(out.data));out.data[5]=0x80u;
    err=p4CanSendFrame(&out);
  }
  xSemaphoreGive(canTxBarrierMutex);return err;
}
// ModelY_CH: DAS_autopilot bits0..2, DAS_autopilotBase bits3..5.
static void chinaRestoreEcho(uint8_t bus,uint32_t id,uint8_t dlc,const uint8_t *data,uint32_t epoch,uint32_t ms){
  if(bus!=P4_CHASSIS||id!=0x331u||dlc!=6u||!data)return;
  portENTER_CRITICAL(&serviceSettingsMux);
  chinaRestoreRxCount++;
  chinaRestoreLastRawValid=true;
  chinaRestoreLastRawMs=ms;
  memcpy(chinaRestoreLastRaw,data,6);
  chinaRestoreRawLog[chinaRestoreRawHead].ms=ms;
  memcpy(chinaRestoreRawLog[chinaRestoreRawHead].data,data,6);
  chinaRestoreRawHead=(uint8_t)((chinaRestoreRawHead+1u)%CHINA_RESTORE_RAW_LOG_CAP);
  if(chinaRestoreRawCount<CHINA_RESTORE_RAW_LOG_CAP)chinaRestoreRawCount++;
  const bool enabled=chinaRestoreEnabled;
  const uint8_t mode=chinaRestoreMode;
  portEXIT_CRITICAL(&serviceSettingsMux);
  if(!enabled||!canTxBarrierMutex||xSemaphoreTake(canTxBarrierMutex,0)!=pdTRUE)return;
  if(!canTxAdministrativeHold&&!canUsbPassive()&&p4CanAllRunning()&&epoch!=0u&&epoch==canTxBarrierState.epoch&&(uint32_t)((uint32_t)millis()-ms)<=100u&&(bus!=p4CanBusB()||twaiNonSummonAdmissionOpen())){
    CanFrame out;out.bus=bus;out.can_id=id;out.can_dlc=dlc;memcpy(out.data,data,dlc);
    out.data[0]=chinaRestoreApplyModeByte0(out.data[0],mode);
    const esp_err_t err=p4CanSendFrame(&out);
    portENTER_CRITICAL(&serviceSettingsMux);
    if(err==ESP_OK){chinaRestoreTxOk++;memcpy(chinaRestoreLastTx,out.data,6);}
    else chinaRestoreTxFail++;
    portEXIT_CRITICAL(&serviceSettingsMux);
  }
  xSemaphoreGive(canTxBarrierMutex);
}
static void chinaRestoreTick(uint32_t now){
  uint8_t raw[6]={};
  uint8_t mode=CHINA_RESTORE_MODE_0X1B;
  bool shouldTx=false;
  portENTER_CRITICAL(&serviceSettingsMux);
  if(chinaRestoreEnabled&&chinaRestoreBurst&&chinaRestoreLastRawValid&&
     (uint32_t)(now-chinaRestoreLastRawMs)<=2500u&&
     (chinaRestoreLastBurstTxMs==0u||(uint32_t)(now-chinaRestoreLastBurstTxMs)>=100u)){
    memcpy(raw,chinaRestoreLastRaw,6);
    mode=chinaRestoreMode;
    chinaRestoreLastBurstTxMs=now;
    shouldTx=true;
  }
  portEXIT_CRITICAL(&serviceSettingsMux);
  if(!shouldTx||!canTxBarrierMutex||xSemaphoreTake(canTxBarrierMutex,0)!=pdTRUE)return;
  if(!canTxAdministrativeHold&&!canUsbPassive()&&p4CanAllRunning()&&(P4_CHASSIS!=p4CanBusB()||twaiNonSummonAdmissionOpen())){
    CanFrame out;out.bus=P4_CHASSIS;out.can_id=0x331u;out.can_dlc=6u;memcpy(out.data,raw,6u);
    out.data[0]=chinaRestoreApplyModeByte0(out.data[0],mode);
    const esp_err_t err=p4CanSendFrame(&out);
    portENTER_CRITICAL(&serviceSettingsMux);
    if(err==ESP_OK){chinaRestoreTxOk++;memcpy(chinaRestoreLastTx,out.data,6);}
    else chinaRestoreTxFail++;
    portEXIT_CRITICAL(&serviceSettingsMux);
  }
  xSemaphoreGive(canTxBarrierMutex);
}
