// ─────────────────────────────────────────────────────────────
// 无限距离召唤（Summon Range Unlock）
//
// 原理
// ----
// 召唤时车机拿「手机 GPS」和「车自身 GPS」算距离，超过原厂半径就提示
// 「距离上限」并停下。这三条帧的 lat/lon 位布局在 DBC 里完全一致
// （Model3 2026.26.6.5 · CH）：
//
//   0x309 UI_locationStatus       车自身位置（GTW 发，1 Hz）
//        UI_latitude   start 0  len 28  signed LE  1e-6 deg
//        UI_longitude  start 28 len 29  signed LE  1e-6 deg
//        UI_gpsAccuracy start 57 len 7  0.2 m
//   0x3DB UI_phoneLocationStatus  手机位置（GTW 发，1 Hz）
//        UI_phoneLatitude  0|28 / UI_phoneLongitude 28|29 / UI_phoneGpsAccuracy 57|7
//   0x3DC UI_summonGoal           召唤目标点（1 Hz）
//        UI_goalLatitude 0|28 / UI_goalLongitude 28|29 / UI_goalOrientation 57|7
//
// 做法：记住最近一条 0x309 的坐标，把每一条 0x3DB 的坐标位换成车的坐标
// 再补发一帧。车算出来的「手机↔车」距离恒为 0，半径判定不再触发；
// 0x3DC 的目标点原样保留，车还是往用户选的点走。
//
// 为什么用主动心跳
// ----------------
// 群里那个思路是把「虚拟手机位置」当成一个固定点，车跑远了再手动挪一次。
// 但那意味着两次刷新之间距离会真的长到 30 米，判定必然在中途某一帧命中，
// 只是把「什么时候停」推迟了。这里改成 **10 Hz 主动心跳**：不等车发
// 0x3DB，也不用等跑到 29 米，只要车坐标是新的，就每 100 ms 用最新车坐标
// 重发一条改写后的 0x3DB。任何时刻车机取到的最后一条手机位置都等于车
// 自己，距离恒 0，不存在「刷新间隙」。
//
// 心跳只在「原厂 0x3DB 还在流」时发（5 秒内有收到），手机断开后不会
// 凭空造位置。
//
// 位级改写
// --------
// lat+lon = 28+29 = 57 bit，正好落在 bit0..56：
//   byte0..6 全 56 位 + byte7 的 bit0（最高位）。
// byte7 的 bit1..7 是精度量，保留手机原值 —— 那是车机判断「手机定位
// 可信度」的输入，跟着改成车的精度反而更不可信。
//
// 诊断
// ----
//   goalM  = 车 ↔ 0x3DC 目标点的距离。停车瞬间若 ≈ 0，说明是「到达目标」。
//   stockM = 车 ↔ 原厂手机坐标（未改写）的距离，用来确认改写确实在起作用。
//   outM   = 车 ↔ 我们发出的 0x3DB 的距离，正常恒 0。
//   carGap = 原厂 0x3DB 的实测间隔，判断车自己发得有多密。
//   hb     = 心跳发出的帧数。
//
// 说明：实车已确认「走一段就停、再按一次又能走」是 DAS 的会话级 leash
// （每段约 35 m），CAN 上没有长度参数也没有重置位。替 UI 发
// UI_selfParkRequest=RESUME 的实验（relay）在实车上从未被触发过，
// 已按用户要求整段移除，只保留坐标改写这条稳定路径。
//
// 安全边界
// --------
//   · 默认关闭，NVS 持久化；只有用户显式打开才动作。
//   · 只在 CAN B 处于 Chassis 时动作（这三帧都在底盘总线）。
//   · 车坐标超过 3 秒没更新就跳过，不拿过期坐标去顶。
//   · 过和普通注入一样的闸门：TX 屏障、管理员挂起、USB 被动、epoch。
//   · 车以为自己还在手机旁边，人可能已经完全看不到车。这是本功能固有
//     的风险，开关说明里必须写清楚。
// ─────────────────────────────────────────────────────────────
#pragma once

#include <math.h>

#define SRU_NS            "feifan"   // 与 feifan_api.h 同一个命名空间
#define SRU_KEY_ON        "sruOn"

#define SRU_CAR_FRESH_MS  3000u      // 车坐标有效期
#define SRU_PHONE_FRESH_MS 5000u     // 原厂 0x3DB 的有效期（决定心跳是否继续）
#define SRU_HB_MS         100u       // 心跳周期 10 Hz
#define SRU_ID_CAR        0x309u
#define SRU_ID_PHONE      0x3DBu
#define SRU_ID_GOAL       0x3DCu

static volatile bool sruEnabled = false;
static uint8_t sruCar[8] = {};                 // 最近一条 0x309 的原始 8 字节
static volatile bool sruCarValid = false;
static volatile uint32_t sruCarMs = 0;

static uint8_t sruPhoneTpl[8] = {};            // 最近一条原厂 0x3DB（取精度位）
static volatile bool sruPhoneValid = false;
static volatile uint32_t sruPhoneMs = 0;

static volatile bool sruGoalValid = false;
static uint8_t sruGoal[8] = {};
static volatile uint32_t sruGoalMs = 0;

static volatile uint32_t sruRx309 = 0;
static volatile uint32_t sruRx3db = 0;
static volatile uint32_t sruRx3dc = 0;
static volatile uint32_t sruCarGapMs = 0;      // 原厂 0x3DB 的实测周期
static volatile uint32_t sruCarGapLastMs = 0;
static volatile uint32_t sruModified = 0;      // 收到后立即改写并发出的
static volatile uint32_t sruHeartbeat = 0;     // 心跳主动发出的
static volatile uint32_t sruSkipped = 0;       // 关着 / 坐标过期 / 门控拒绝
static volatile uint32_t sruTxFail = 0;
static volatile uint32_t sruLastMs = 0;
static volatile uint32_t sruHbMs = 0;

static uint8_t sruLastIn[8] = {};
static uint8_t sruLastOut[8] = {};
static volatile bool sruLastOutValid = false;

// ── NVS ───────────────────────────────────────────────────────
static void sruLoad() {
  Preferences p;
  if (!p.begin(SRU_NS, true)) return;
  sruEnabled = p.getBool(SRU_KEY_ON, false);
  p.end();
}

static bool sruSet(bool on, const char *&note) {
  note = "applied";
  Preferences p;
  if (!p.begin(SRU_NS, false)) {
    note = "nvs-open-failed";
    return false;
  }
  const size_t n = p.putBool(SRU_KEY_ON, on);
  p.end();
  if (n == 0) {
    note = "nvs-write-failed";
    return false;
  }
  sruEnabled = on;
  return true;
}

// ── 坐标工具 ──────────────────────────────────────────────────
// 0x309 / 0x3DB / 0x3DC 的坐标位完全相同：lat bit0..27、lon bit28..56，
// 都是 signed little-endian。这里按 bit 取，避免依赖字节对齐。
static void sruCoords(const uint8_t *b, int32_t &latE6, int32_t &lonE6) {
  uint64_t raw = 0;
  for (uint8_t i = 0; i < 8; i++) raw |= ((uint64_t)b[i]) << (8u * i);
  int32_t lat = (int32_t)(raw & 0x0FFFFFFFull);
  if (lat & 0x08000000) lat -= 0x10000000;          // 28 bit 补码
  int64_t lon = (int64_t)((raw >> 28) & 0x1FFFFFFFull);
  if (lon & 0x10000000) lon -= 0x20000000;          // 29 bit 补码
  latE6 = lat;
  lonE6 = (int32_t)lon;
}

// 两点距离（米），1e-6 度输入。短距离用等距圆柱近似足够。
static int32_t sruDistanceM(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2) {
  const float kDegToRad = 0.0174532925f;
  const float dLat = (float)(lat2 - lat1) * 1e-6f;
  const float dLon = (float)(lon2 - lon1) * 1e-6f;
  const float cosLat = cosf((float)lat1 * 1e-6f * kDegToRad);
  const float mLat = dLat * 111320.0f;
  const float mLon = dLon * 111320.0f * cosLat;
  const float d = sqrtf(mLat * mLat + mLon * mLon);
  if (d > 20000.0f) return 20000;
  return (int32_t)(d + 0.5f);
}

// ── 车坐标：0x309 ─────────────────────────────────────────────
static void sruObserveCar(const twai_message_t &f) {
  if (f.extd || f.rtr || f.data_length_code < 8) return;
  sruRx309++;
  for (uint8_t i = 0; i < 8; i++) sruCar[i] = f.data[i];
  sruCarValid = true;
  sruCarMs = (uint32_t)millis();
}

// ── 召唤目标：0x3DC（只读，用于诊断）──────────────────────────
static void sruObserveGoal(const twai_message_t &f) {
  if (f.extd || f.rtr || f.data_length_code < 8) return;
  sruRx3dc++;
  for (uint8_t i = 0; i < 8; i++) sruGoal[i] = f.data[i];
  sruGoalValid = true;
  sruGoalMs = (uint32_t)millis();
}

// ── 组帧 + 发送（调用者不必持锁）─────────────────────────────
// tpl 提供 byte7 的精度位；坐标一律用车坐标覆盖。
static esp_err_t sruSendPatched(const uint8_t *tpl, bool fromHeartbeat) {
  twai_message_t out = {};
  out.identifier = SRU_ID_PHONE;
  out.extd = 0;
  out.rtr = 0;
  out.data_length_code = 8;
  for (uint8_t i = 0; i < 7; i++) out.data[i] = sruCar[i];
  out.data[7] = (uint8_t)((tpl[7] & 0xFEu) | (sruCar[7] & 0x01u));

  if (!canTxBarrierMutex || xSemaphoreTake(canTxBarrierMutex, 0) != pdTRUE) {
    sruSkipped++;
    return ESP_ERR_TIMEOUT;
  }
  const uint32_t epoch = canTxBarrierState.epoch;   // 已持锁，不可再调 snapshot
  esp_err_t err;
  if (!canTxBarrierAllowsMaskedPure(canTxBarrierState, epoch, CAN_TX_FRESH_VH)) {
    err = ESP_ERR_INVALID_STATE;
  } else {
    err = p4CanSendB(&out, 0);
  }
  xSemaphoreGive(canTxBarrierMutex);

  if (err == ESP_OK) {
    if (fromHeartbeat) sruHeartbeat++;
    else sruModified++;
    sruLastMs = (uint32_t)millis();
    for (uint8_t i = 0; i < 8; i++) sruLastOut[i] = out.data[i];
    sruLastOutValid = true;
  } else {
    sruTxFail++;
  }
  return err;
}

static bool sruGatesOpen() {
  if (!sruEnabled) return false;
  if (!sruCarValid || (uint32_t)(millis() - sruCarMs) > SRU_CAR_FRESH_MS) return false;
  if (!activeCanBIsChassis() || !twaiReady || canTxAdministrativeHold || canUsbPassive()) return false;
  return true;
}

// ── 手机坐标：0x3DB → 改成车的坐标再补发 ───────────────────────
static void sruHandlePhone(const twai_message_t &f) {
  if (f.extd || f.rtr || f.data_length_code < 8) return;
  sruRx3db++;
  const uint32_t nowMs = (uint32_t)millis();
  if (sruCarGapLastMs != 0u)
    sruCarGapMs = (uint32_t)(nowMs - sruCarGapLastMs);
  sruCarGapLastMs = nowMs ? nowMs : 1u;
  sruPhoneMs = nowMs;
  for (uint8_t i = 0; i < 8; i++) sruPhoneTpl[i] = f.data[i];
  sruPhoneValid = true;
  if (!sruEnabled) { sruSkipped++; return; }
  if (!sruGatesOpen()) { sruSkipped++; return; }
  for (uint8_t i = 0; i < 8; i++) sruLastIn[i] = f.data[i];
  sruSendPatched(f.data, false);
}

// ── 心跳：10 Hz 主动刷新虚拟手机位置 ─────────────────────────
// 比「跑到 29 米再刷新」更彻底：任何一次车机取数，最后一条 0x3DB 都是
// 我们刚发的，距离不会在中途长到触发判定。
static void sruTick() {
  if (!sruEnabled) return;
  if (!sruPhoneValid || (uint32_t)(millis() - sruPhoneMs) > SRU_PHONE_FRESH_MS) return;
  const uint32_t now = (uint32_t)millis();
  if ((uint32_t)(now - sruHbMs) < SRU_HB_MS) return;
  sruHbMs = now;
  if (!sruGatesOpen()) return;
  sruSendPatched(sruPhoneTpl, true);
}

static void sruTask(void *param) {
  (void)param;
  TickType_t lastWake = xTaskGetTickCount();
  for (;;) {
    sruTick();
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(20));
  }
}

// ── 状态 JSON ─────────────────────────────────────────────────
static void sruAppendHex(String &j, const uint8_t *b, bool valid) {
  j += '"';
  if (valid) {
    for (uint8_t i = 0; i < 8; i++) {
      char t[3];
      snprintf(t, sizeof(t), "%02X", b[i]);
      j += t;
    }
  }
  j += '"';
}

static String summonRangeUnlockJson() {
  const uint32_t now = (uint32_t)millis();
  const bool carFresh = sruCarValid && (uint32_t)(now - sruCarMs) <= SRU_CAR_FRESH_MS;

  int32_t carLat = 0, carLon = 0, phoneLat = 0, phoneLon = 0, goalLat = 0, goalLon = 0;
  int32_t goalM = -1, stockM = -1, outM = -1;
  if (sruCarValid) sruCoords(sruCar, carLat, carLon);
  // stockM：原厂手机坐标离车多远（也就是没改写时车会看到的距离）。
  if (sruCarValid && sruPhoneValid) {
    sruCoords(sruPhoneTpl, phoneLat, phoneLon);
    stockM = sruDistanceM(carLat, carLon, phoneLat, phoneLon);
  }
  // goalM：车到召唤目标点的距离。停车瞬间它接近 0 就是「到了」，不是半径。
  if (sruCarValid && sruGoalValid && (uint32_t)(now - sruGoalMs) <= 10000u) {
    sruCoords(sruGoal, goalLat, goalLon);
    goalM = sruDistanceM(carLat, carLon, goalLat, goalLon);
  }
  // outM：我们实际发出的 0x3DB 与车的距离。正常应恒为 0（或 1 m 量化误差）。
  // 若它等于 stockM，说明改写根本没生效（位没对齐 / 帧没发出去）。
  if (sruCarValid && sruLastOutValid) {
    int32_t oLat = 0, oLon = 0;
    sruCoords(sruLastOut, oLat, oLon);
    outM = sruDistanceM(carLat, carLon, oLat, oLon);
  }

  String j = "{";
  j += "\"enabled\":"; j += sruEnabled ? "true" : "false";
  j += ",\"supported\":"; j += activeCanBIsChassis() ? "true" : "false";
  j += ",\"carValid\":"; j += carFresh ? "true" : "false";
  j += ",\"carAgeMs\":"; j += String((unsigned long)(sruCarValid ? (uint32_t)(now - sruCarMs) : 0));
  j += ",\"goalValid\":"; j += sruGoalValid ? "true" : "false";
  j += ",\"goalM\":"; j += String((long)goalM);
  j += ",\"stockM\":"; j += String((long)stockM);
  j += ",\"outM\":"; j += String((long)outM);
  j += ",\"carGapMs\":"; j += String((unsigned long)sruCarGapMs);
  j += ",\"rx309\":"; j += String((unsigned long)sruRx309);
  j += ",\"rx3db\":"; j += String((unsigned long)sruRx3db);
  j += ",\"rx3dc\":"; j += String((unsigned long)sruRx3dc);
  j += ",\"modified\":"; j += String((unsigned long)sruModified);
  j += ",\"hb\":"; j += String((unsigned long)sruHeartbeat);
  j += ",\"skipped\":"; j += String((unsigned long)sruSkipped);
  j += ",\"txFail\":"; j += String((unsigned long)sruTxFail);
  j += ",\"lastMs\":"; j += String((unsigned long)sruLastMs);
  j += ",\"carHex\":"; sruAppendHex(j, sruCar, sruCarValid);
  j += ",\"inHex\":"; sruAppendHex(j, sruLastIn, sruLastOutValid);
  j += ",\"outHex\":"; sruAppendHex(j, sruLastOut, sruLastOutValid);
  j += "}";
  return j;
}
