#pragma once
#include <nvs.h>
#include <esp_timer.h>
#include "fast_boot_pure.h"

// Single-blob NVS fast-boot snapshot stored in the existing "p4meta" namespace
// so both Factory Reset and Keep-BLE Reset clear it automatically.
static constexpr const char *FAST_BOOT_NVS_NAMESPACE = "p4meta";
static constexpr const char *FAST_BOOT_NVS_KEY = "fastboot";

static volatile bool fastBootUsed = false;
static volatile bool fastBootSnapshotReady = false;
static volatile bool fastBootDirty = false;
static volatile uint32_t fastBootLoadUs = 0;
static volatile uint32_t bootCanReadyMs = 0;

struct FastBootS3xyDevice {
  uint8_t used;
  uint8_t addressType;
  uint8_t addressTypeKnown;
  uint8_t singleAction;
  uint8_t doubleAction;
  uint8_t longAction;
  uint8_t autoConnect;
  uint8_t peerIdLen;
  uint8_t identityPersistVerified;
  char address[24];
  char name[28];
  char idHex[64];
  uint8_t peerId[S3XY_PEER_ID_MAX];
};

struct FastBootSnapshot {
  FastBootHeaderPure header;

  // Vehicle profile & GPIO & USB mode
  uint8_t canUsbPassiveMode;
  uint8_t vehicleProfile;
  uint8_t vehicleTopology;
  uint8_t turnSignalVariant;
  uint8_t vehicleMigrationNotice;
  uint8_t gpioValid;
  uint8_t gpioTx[3];
  uint8_t gpioRx[3];

  // NVS schema & top-level feature flags
  uint16_t nvsSchemaVersion;
  uint8_t labMenuEnabled;
  uint8_t doorOpenCancelEnabled;
  uint8_t driverMonitoringDisableEnabled;
  uint8_t isaSuppressionEnabled;
  uint8_t chinaRestoreEnabled;

  // Feature config (blinker, AP drive profile, right-scroll, TSL9 periodic)
  uint8_t blinkerTxMode;
  uint8_t apDriveProfileEnabled;
  uint8_t apDriveProfileRegenRaw;
  uint8_t nagTorqueRightScrollEnabled;
  uint16_t nagTorqueRightScrollIntervalSeconds;
  uint8_t nagTorqueRightScrollPattern;
  uint8_t nagTsl9RightPeriodicEnabled;
  uint16_t nagTsl9RightPeriodicIntervalSeconds;

  // FSD settings
  uint8_t fsdSettingsEnabled;
  uint8_t fsdSettingsSuspendAp;
  uint8_t fsdSettingsValues;

  // SmartShift
  gearshift::Config gearShiftConfig;

  // Lighting
  uint8_t lightingPermission;
  uint8_t lightingBrakeMode;

  // Continuous AP
  ContApConfig continuousApConfig;

  // Nag & Mode H
  NagStoredSnapshot nagSnapshot;

  // Summon / TLSSC / Auto Blinker
  uint8_t tlsscEnabled;
  uint8_t tlsscHighwayGateEnabled;
  uint8_t tlsscBlockInNoa;
  uint8_t blinkAEnabled;
  uint32_t blinkADelayMs;
  uint8_t blinkANoaStabilizationSeconds;
  uint8_t blinkACancelPauseSeconds;

  // ULC / 0x3F8
  uint8_t lab3f8AlcMode;
  uint8_t lab3f8UlcBlindMode;
  uint8_t lab3f8UlcOffHighwayMode;
  uint8_t ulcNoConfirmEnabled;
  uint8_t ulcNoConfirmTimingMode;

  // Vision control
  uint8_t visionControlRequestDisabledState;
  uint8_t visionControlBus;

  // Auto lane change 0x293
  uint8_t uiAutoLaneChangeEnabled;
  uint8_t uiAutoLaneChangeTargetBus;

  // Country / map override
  uint8_t countryOverrideMode;
  uint8_t countryOverrideMapMode;

  // R79
  R79ApGateConfigPure r79ApGateConfig;
  uint8_t r79Bit18Policy;
  uint8_t r79Hw3Enabled;
  uint8_t r79Mode1TxWaitMode;
  uint8_t r79Mode1ReinjectEnabled;
  uint16_t r79Mode1DelayMs;

  // Preheat
  uint8_t preheatMenuEnabled;
  uint8_t preheatEnabled;
  int16_t preheatTargetCx10;

  // S3XY BLE
  uint8_t s3xyAutoEnabled;
  uint8_t s3xyBluetoothEnabled;
  FastBootS3xyDevice s3xyDevices[S3XY_MAX_DEVICES];
};

static inline uint32_t fastBootPayloadCrc32(const FastBootSnapshot &snap) {
  const uint8_t *base = reinterpret_cast<const uint8_t *>(&snap);
  const size_t offset = sizeof(FastBootHeaderPure);
  return fastBootCrc32Pure(base + offset, sizeof(FastBootSnapshot) - offset);
}

static inline void fastBootMarkDirty() {
  __atomic_store_n(&fastBootDirty, true, __ATOMIC_RELEASE);
}

static void fastBootCaptureFromRuntime(FastBootSnapshot &out) {
  memset(&out, 0, sizeof(out));

  out.canUsbPassiveMode = canUsbPassive() ? 1u : 0u;
  out.vehicleProfile = activeVehicleProfile;
  out.vehicleTopology = activeVehicleTopology;
  out.turnSignalVariant = (uint8_t)activeTurnSignalVariant;
  out.vehicleMigrationNotice = vehicleProfileMigrationNotice ? 1u : 0u;
  out.gpioValid = p4CanGpioValid ? 1u : 0u;
  for (uint8_t bus = 0; bus < 3u; ++bus) {
    out.gpioTx[bus] = (uint8_t)p4CanTxPins[bus];
    out.gpioRx[bus] = (uint8_t)p4CanRxPins[bus];
  }

  out.nvsSchemaVersion = nvsSchemaVersion;
  out.labMenuEnabled = labMenuEnabled ? 1u : 0u;
  out.doorOpenCancelEnabled = doorOpenCancelEnabled ? 1u : 0u;

  portENTER_CRITICAL(&driverMonitoringControlMux);
  out.driverMonitoringDisableEnabled = driverMonitoringDisableEnabled ? 1u : 0u;
  portEXIT_CRITICAL(&driverMonitoringControlMux);

  portENTER_CRITICAL(&isaSuppressionControlMux);
  out.isaSuppressionEnabled = isaSuppressionEnabled ? 1u : 0u;
  portEXIT_CRITICAL(&isaSuppressionControlMux);

  portENTER_CRITICAL(&serviceSettingsMux);
  out.chinaRestoreEnabled = chinaRestoreEnabled ? 1u : 0u;
  portEXIT_CRITICAL(&serviceSettingsMux);

  portENTER_CRITICAL(&blinkAMux);
  out.blinkerTxMode = blinkerTxMode;
  out.blinkAEnabled = blinkAEnabled ? 1u : 0u;
  out.blinkADelayMs = blinkADelayMs;
  out.blinkANoaStabilizationSeconds = blinkANoaStabilizationSeconds;
  out.blinkACancelPauseSeconds = blinkACancelPauseSeconds;
  portEXIT_CRITICAL(&blinkAMux);

  out.apDriveProfileEnabled = apDriveProfileEnabled ? 1u : 0u;
  out.apDriveProfileRegenRaw = apDriveProfileRegenRaw;

  portENTER_CRITICAL(&nagRightScrollMux);
  out.nagTorqueRightScrollEnabled = nagTorqueRightScrollEnabled ? 1u : 0u;
  out.nagTorqueRightScrollIntervalSeconds = nagTorqueRightScrollIntervalSeconds;
  out.nagTorqueRightScrollPattern = nagTorqueRightScrollPattern;
  out.nagTsl9RightPeriodicEnabled = nagTsl9RightPeriodicEnabled ? 1u : 0u;
  out.nagTsl9RightPeriodicIntervalSeconds = nagTsl9RightPeriodicIntervalSeconds;
  portEXIT_CRITICAL(&nagRightScrollMux);

  portENTER_CRITICAL(&fsdSettingsMux);
  out.fsdSettingsEnabled = fsdSettingsEnabled ? 1u : 0u;
  out.fsdSettingsSuspendAp = fsdSettingsSuspendAp ? 1u : 0u;
  out.fsdSettingsValues = fsdSettingsValues;
  portEXIT_CRITICAL(&fsdSettingsMux);

  portENTER_CRITICAL(&gearShiftMux);
  out.gearShiftConfig = gearShiftConfig;
  portEXIT_CRITICAL(&gearShiftMux);

  portENTER_CRITICAL(&lightingSettingsMux);
  out.lightingPermission = lightingPermission ? 1u : 0u;
  out.lightingBrakeMode = lightingBrakeMode;
  portEXIT_CRITICAL(&lightingSettingsMux);

  portENTER_CRITICAL(&continuousApMux);
  out.continuousApConfig = continuousApConfig;
  portEXIT_CRITICAL(&continuousApMux);

  out.nagSnapshot.version = 1u;
  out.nagSnapshot.config = nagCfg;
  portENTER_CRITICAL(&nagHumanMux);
  out.nagSnapshot.human = modeHConfig;
  out.nagSnapshot.variant = nagHumanVariant;
  portEXIT_CRITICAL(&nagHumanMux);
  out.nagSnapshot.scroll = nagScrollRuntimeSnapshot();

  out.tlsscEnabled = tlsscEnabled ? 1u : 0u;
  out.tlsscHighwayGateEnabled = tlsscHighwayGateEnabled ? 1u : 0u;
  out.tlsscBlockInNoa = tlsscBlockInNoa ? 1u : 0u;

  portENTER_CRITICAL(&lab3f8Mux);
  out.lab3f8AlcMode = lab3f8AlcMode;
  out.lab3f8UlcBlindMode = lab3f8UlcBlindMode;
  out.lab3f8UlcOffHighwayMode = lab3f8UlcOffHighwayMode;
  out.ulcNoConfirmEnabled = ulcNoConfirmEnabled ? 1u : 0u;
  out.ulcNoConfirmTimingMode = ulcNoConfirmTimingMode;
  portEXIT_CRITICAL(&lab3f8Mux);

  portENTER_CRITICAL(&r79LabMux);
  out.visionControlRequestDisabledState = visionControlRequestDisabledState ? 1u : 0u;
  out.visionControlBus = visionControlBus;
  out.r79Bit18Policy = r79Bit18Policy;
  out.r79Hw3Enabled = r79Hw3Enabled ? 1u : 0u;
  out.r79Mode1TxWaitMode = r79Mode1TxWaitMode;
  out.r79Mode1ReinjectEnabled = r79Mode1ReinjectEnabled ? 1u : 0u;
  out.r79Mode1DelayMs = r79Mode1DelayMs;
  portEXIT_CRITICAL(&r79LabMux);

  portENTER_CRITICAL(&autoLc293Mux);
  out.uiAutoLaneChangeEnabled = uiAutoLaneChangeEnabled ? 1u : 0u;
  out.uiAutoLaneChangeTargetBus = uiAutoLaneChangeTargetBus;
  portEXIT_CRITICAL(&autoLc293Mux);

  portENTER_CRITICAL(&countryOverrideMux);
  out.countryOverrideMode = countryOverrideMode;
  out.countryOverrideMapMode = countryOverrideMapMode;
  portEXIT_CRITICAL(&countryOverrideMux);

  portENTER_CRITICAL(&stateMux);
  out.r79ApGateConfig = r79ApGateConfig;
  portEXIT_CRITICAL(&stateMux);

  out.preheatMenuEnabled = preheatMenuEnabled ? 1u : 0u;
  out.preheatEnabled = preheatEnabled ? 1u : 0u;
  out.preheatTargetCx10 = preheatTargetCx10;

  portENTER_CRITICAL(&s3xyMux);
  out.s3xyAutoEnabled = s3xyAutoEnabled ? 1u : 0u;
  out.s3xyBluetoothEnabled = s3xyBluetoothEnabled ? 1u : 0u;
  for (uint8_t i = 0; i < S3XY_MAX_DEVICES; ++i) {
    FastBootS3xyDevice &dst = out.s3xyDevices[i];
    const S3xyDeviceSlot &src = s3xyDevices[i];
    dst.used = src.used ? 1u : 0u;
    dst.addressType = src.addressType;
    dst.addressTypeKnown = src.addressTypeKnown ? 1u : 0u;
    dst.singleAction = src.singleAction;
    dst.doubleAction = src.doubleAction;
    dst.longAction = src.longAction;
    dst.autoConnect = src.autoConnect ? 1u : 0u;
    dst.peerIdLen = src.peerIdLen <= S3XY_PEER_ID_MAX ? src.peerIdLen : 0u;
    dst.identityPersistVerified = src.identityPersistVerified ? 1u : 0u;
    memcpy(dst.address, src.address, sizeof(dst.address));
    dst.address[sizeof(dst.address) - 1] = '\0';
    memcpy(dst.name, src.name, sizeof(dst.name));
    dst.name[sizeof(dst.name) - 1] = '\0';
    memcpy(dst.idHex, src.idHex, sizeof(dst.idHex));
    dst.idHex[sizeof(dst.idHex) - 1] = '\0';
    if (dst.peerIdLen > 0u) {
      memcpy(dst.peerId, src.peerId, dst.peerIdLen);
    }
  }
  portEXIT_CRITICAL(&s3xyMux);

  out.header.magic = FAST_BOOT_MAGIC;
  out.header.formatVersion = FAST_BOOT_FORMAT_VERSION;
  out.header.structSize = (uint16_t)sizeof(FastBootSnapshot);
  out.header.fwHash = fastBootFwVersionHashPure(FW_VERSION);
  out.header.crc32 = fastBootPayloadCrc32(out);
}

static bool fastBootApplyToRuntime(const FastBootSnapshot &snap) {
  const uint32_t expectedFwHash = fastBootFwVersionHashPure(FW_VERSION);
  const uint32_t actualCrc = fastBootPayloadCrc32(snap);
  if (!fastBootHeaderValidPure(snap.header, sizeof(FastBootSnapshot), expectedFwHash, actualCrc)) {
    return false;
  }

  if (!vehicleProfileValid(snap.vehicleProfile) ||
      !vehicleProfileTopologyValid(snap.vehicleProfile, snap.vehicleTopology) ||
      !vehicleProfileTurnValid(snap.vehicleProfile, snap.vehicleTopology, snap.turnSignalVariant)) {
    return false;
  }

  P4CanGpioMap gpioMap{};
  for (uint8_t bus = 0; bus < 3u; ++bus) {
    gpioMap.tx[bus] = snap.gpioTx[bus];
    gpioMap.rx[bus] = snap.gpioRx[bus];
  }
  if (!snap.gpioValid || !p4CanGpioMapValidPure(gpioMap)) {
    return false;
  }

  if (snap.nagSnapshot.version != 1u ||
      !nagModePersistedIdSupported(snap.nagSnapshot.config.mode) ||
      !modeHConfigValidPure(snap.nagSnapshot.human)) {
    return false;
  }

  if (!fastBootPayloadBoundsValidPure(
          snap.lightingBrakeMode,
          snap.lab3f8UlcBlindMode,
          snap.lab3f8UlcOffHighwayMode,
          snap.r79ApGateConfig.delaySeconds,
          snap.r79ApGateConfig.mode)) {
    return false;
  }

  if (!preheatSettingsMutex) preheatSettingsMutex = xSemaphoreCreateMutex();
  if (!preheatSettingsMutex) return false;

  __atomic_store_n(&canUsbPassiveMode, snap.canUsbPassiveMode != 0u, __ATOMIC_RELEASE);

  activeVehicleProfile = snap.vehicleProfile;
  activeVehicleTopology = snap.vehicleTopology;
  activeTurnSignalVariant = (TurnSignalVariant)snap.turnSignalVariant;
  vehicleProfileMigrationNotice = snap.vehicleMigrationNotice != 0u;
  vehicleProfileSetupMode = false;
  vehicleProfileNvsError = false;

  for (uint8_t bus = 0; bus < 3u; ++bus) {
    p4CanTxPins[bus] = gpioMap.tx[bus];
    p4CanRxPins[bus] = gpioMap.rx[bus];
  }
  p4CanGpioLastError = "";
  p4CanGpioValid = true;

  nvsSchemaVersion = snap.nvsSchemaVersion;
  nvsSchemaBootVersion = snap.nvsSchemaVersion;
  featureConfigNvsReadOk = true;
  featureCfgReadOk = true;
  summonCfgReadOk = true;
  ulcCfgReadOk = true;
  autoLaneChangeCfgReadOk = true;
  r79CfgReadOk = true;
  gearShiftConfigReadOk = true;
  nagNvsReadError = false;

  labMenuEnabled = snap.labMenuEnabled != 0u;
  doorOpenCancelEnabled = (activeProfileBodyControlsSupported() || activeProfileIsYl()) &&
                          (snap.doorOpenCancelEnabled != 0u);

  portENTER_CRITICAL(&driverMonitoringControlMux);
  driverMonitoringDisableEnabled = snap.driverMonitoringDisableEnabled != 0u;
  portEXIT_CRITICAL(&driverMonitoringControlMux);

  portENTER_CRITICAL(&isaSuppressionControlMux);
  isaSuppressionEnabled = snap.isaSuppressionEnabled != 0u;
  portEXIT_CRITICAL(&isaSuppressionControlMux);

  portENTER_CRITICAL(&serviceSettingsMux);
  chinaRestoreEnabled = snap.chinaRestoreEnabled != 0u;
  portEXIT_CRITICAL(&serviceSettingsMux);

  portENTER_CRITICAL(&blinkAMux);
  blinkerTxMode = blinkerTxStoredModePure(snap.blinkerTxMode, activeProfileIsYl());
  blinkAEnabled = snap.blinkAEnabled != 0u;
  blinkADelayMs = constrain(snap.blinkADelayMs, (uint32_t)0u, (uint32_t)30000u);
  blinkANoaStabilizationSeconds =
      autoBlinkerNoaStabilizationSecondsSanitizePure(snap.blinkANoaStabilizationSeconds);
  blinkACancelPauseSeconds =
      autoBlinkerCancelPauseSecondsSanitizePure(snap.blinkACancelPauseSeconds);
  portEXIT_CRITICAL(&blinkAMux);

  apDriveProfileEnabled = activeProfileApDriveProfileSupported() && (snap.apDriveProfileEnabled != 0u);
  apDriveProfileRegenRaw = apDriveRegenRawSelectablePure(snap.apDriveProfileRegenRaw)
      ? snap.apDriveProfileRegenRaw : AP_DRIVE_REGEN_REDUCED_RAW;

  portENTER_CRITICAL(&nagRightScrollMux);
  nagTorqueRightScrollEnabled = snap.nagTorqueRightScrollEnabled != 0u;
  nagTorqueRightScrollIntervalSeconds =
      apRightScrollIntervalSanitizePure(snap.nagTorqueRightScrollIntervalSeconds);
  nagTorqueRightScrollPattern =
      nagRightScrollPatternSanitize(snap.nagTorqueRightScrollPattern);
  nagTsl9RightPeriodicEnabled = snap.nagTsl9RightPeriodicEnabled != 0u;
  nagTsl9RightPeriodicIntervalSeconds =
      apRightScrollIntervalSanitizePure(snap.nagTsl9RightPeriodicIntervalSeconds);
  portEXIT_CRITICAL(&nagRightScrollMux);

  portENTER_CRITICAL(&fsdSettingsMux);
  fsdSettingsEnabled = snap.fsdSettingsEnabled != 0u;
  fsdSettingsSuspendAp = snap.fsdSettingsSuspendAp != 0u;
  fsdSettingsValues = snap.fsdSettingsValues & 2u;
  portEXIT_CRITICAL(&fsdSettingsMux);

  portENTER_CRITICAL(&gearShiftMux);
  gearShiftConfig = gearshift::configValid(snap.gearShiftConfig)
      ? snap.gearShiftConfig : gearshift::Config{};
  if (!gearshift::configValid(snap.gearShiftConfig)) gearShiftEngine.reset();
  portEXIT_CRITICAL(&gearShiftMux);

  portENTER_CRITICAL(&lightingSettingsMux);
  lightingPermission = snap.lightingPermission != 0u;
  lightingBrakeMode = snap.lightingBrakeMode;
  portEXIT_CRITICAL(&lightingSettingsMux);

  portENTER_CRITICAL(&continuousApMux);
  continuousApConfig = snap.continuousApConfig;
  ++continuousApGeneration;
  portEXIT_CRITICAL(&continuousApMux);

  nagScrollRuntimeRestore(snap.nagSnapshot.scroll);
  nagCfg = snap.nagSnapshot.config;
  nagCfgClampAll(nagCfg);
  nagCfgApplyActiveProfilePolicy(nagCfg, true);
  portENTER_CRITICAL(&nagHumanMux);
  nagHumanVariant = nagModeHVariantValidPure(snap.nagSnapshot.variant)
      ? snap.nagSnapshot.variant : nagModeHDefaultVariantPure();
  modeHConfig = snap.nagSnapshot.human;
  modeHState = ModeHStatePure{};
  modeHInitialized = false;
  portEXIT_CRITICAL(&nagHumanMux);
  nagRxSelectorsRefreshFromConfig();

  tlsscEnabled = snap.tlsscEnabled != 0u;
  tlsscHighwayGateEnabled = snap.tlsscHighwayGateEnabled != 0u;
  tlsscBlockInNoa = snap.tlsscBlockInNoa != 0u;
  tlsscInjectedActive = false;
  tlsscClearPending = false;

  portENTER_CRITICAL(&lab3f8Mux);
  lab3f8AlcMode = snap.lab3f8AlcMode;
  lab3f8UlcBlindMode = snap.lab3f8UlcBlindMode;
  lab3f8UlcOffHighwayMode = snap.lab3f8UlcOffHighwayMode;
  ulcNoConfirmEnabled = activeProfileUlcNoConfirmSupported() && (snap.ulcNoConfirmEnabled != 0u);
  ulcNoConfirmTimingMode = ulcNoConfirmTimingValidPure(snap.ulcNoConfirmTimingMode)
      ? snap.ulcNoConfirmTimingMode : ULC_NO_CONFIRM_TIMING_AP_ACTIVE_ONLY_PURE;
  portEXIT_CRITICAL(&lab3f8Mux);

  portENTER_CRITICAL(&r79LabMux);
  visionControlRequestDisabledState = snap.visionControlRequestDisabledState != 0u;
  visionControlBus = (activeVehicleProfile == VEHICLE_MODEL_YL)
      ? VISION_CONTROL_CHASSIS_PURE : snap.visionControlBus;
  r79Bit18Policy = r79Bit18PolicySanitizePure(snap.r79Bit18Policy);
  r79Hw3Enabled = snap.r79Hw3Enabled != 0u;
  r79Mode1TxWaitMode = r79Mode1WaitModeSanitizePure(snap.r79Mode1TxWaitMode);
  r79Mode1ReinjectEnabled = snap.r79Mode1ReinjectEnabled != 0u;
  r79Mode1DelayMs = r79FixedQuietDelaySanitizePure(snap.r79Mode1DelayMs);
  r79FixedQuietState = {};
  r79RetryPending = false;
  r79RetryIndex = 0u;
  r79RetryOriginKind = R79LAB_TX_NONE;
  r79RetryDueMs = 0u;
  r79RetryGeneration = 0u;
  r79RetryApOnly = false;
  r79RetryApGeneration = 0u;
  portEXIT_CRITICAL(&r79LabMux);

  portENTER_CRITICAL(&autoLc293Mux);
  uiAutoLaneChangeEnabled = snap.uiAutoLaneChangeEnabled != 0u;
  uiAutoLaneChangeTargetBus = uiAutoLaneChangeBusTargetValidPure(snap.uiAutoLaneChangeTargetBus)
      ? snap.uiAutoLaneChangeTargetBus : UI_AUTO_LC_BUS_BOTH_PURE;
  portEXIT_CRITICAL(&autoLc293Mux);

  portENTER_CRITICAL(&countryOverrideMux);
  countryOverrideMode = countryOverrideModeValidPure(snap.countryOverrideMode)
      ? snap.countryOverrideMode : COUNTRY_OVERRIDE_STOCK_PURE;
  countryOverrideMapMode = mapRegionModeValidPure(snap.countryOverrideMapMode)
      ? snap.countryOverrideMapMode : MAP_REGION_STOCK_PURE;
  portEXIT_CRITICAL(&countryOverrideMux);

  portENTER_CRITICAL(&stateMux);
  r79ApGateConfig = snap.r79ApGateConfig;
  r79ApGateSession = {};
  portEXIT_CRITICAL(&stateMux);

  preheatMenuEnabled = snap.preheatMenuEnabled != 0u;
  preheatEnabled = snap.preheatEnabled != 0u;
  preheatTargetCx10 = preheatClampTargetCx10(snap.preheatTargetCx10);

  const uint32_t nowMs = millis();
  portENTER_CRITICAL(&s3xyMux);
  s3xyAutoEnabled = snap.s3xyAutoEnabled != 0u;
  s3xyBluetoothEnabled = snap.s3xyBluetoothEnabled != 0u;
  for (uint8_t i = 0; i < S3XY_MAX_DEVICES; ++i) {
    const FastBootS3xyDevice &src = snap.s3xyDevices[i];
    S3xyDeviceSlot &dst = s3xyDevices[i];
    dst = {};
    if (!src.used) continue;
    dst.used = true;
    memcpy(dst.address, src.address, sizeof(dst.address));
    dst.address[sizeof(dst.address) - 1] = '\0';
    memcpy(dst.name, src.name, sizeof(dst.name));
    dst.name[sizeof(dst.name) - 1] = '\0';
    memcpy(dst.idHex, src.idHex, sizeof(dst.idHex));
    dst.idHex[sizeof(dst.idHex) - 1] = '\0';
    dst.peerIdLen = src.peerIdLen <= S3XY_PEER_ID_MAX ? src.peerIdLen : 0u;
    if (dst.peerIdLen > 0u) memcpy(dst.peerId, src.peerId, dst.peerIdLen);
    dst.identityPersistVerified = src.identityPersistVerified != 0u;
    dst.addressType = src.addressType;
    dst.addressTypeKnown = src.addressTypeKnown != 0u;
    dst.singleAction = src.singleAction;
    dst.doubleAction = src.doubleAction;
    dst.longAction = src.longAction;
    dst.autoConnect = src.autoConnect != 0u;
    dst.state = s3xyBluetoothEnabled ? S3XY_MAP_IDLE : S3XY_MAP_OFF;
    dst.rssi = -127;
    dst.nextAttemptMs = (s3xyBluetoothEnabled && s3xyAutoEnabled && dst.autoConnect)
        ? (nowMs + S3XY_AUTO_BOOT_DELAY_MS + (uint32_t)i * 500u) : 0u;
  }
  portEXIT_CRITICAL(&s3xyMux);

  return true;
}

static bool fastBootTryLoad() {
  const int64_t t0 = esp_timer_get_time();
  nvs_handle_t handle;
  if (nvs_open(FAST_BOOT_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
    return false;
  }
  size_t size = 0;
  esp_err_t err = nvs_get_blob(handle, FAST_BOOT_NVS_KEY, nullptr, &size);
  if (err != ESP_OK || size != sizeof(FastBootSnapshot)) {
    nvs_close(handle);
    return false;
  }
  FastBootSnapshot snap;
  err = nvs_get_blob(handle, FAST_BOOT_NVS_KEY, &snap, &size);
  nvs_close(handle);
  if (err != ESP_OK || size != sizeof(FastBootSnapshot)) {
    return false;
  }
  if (!fastBootApplyToRuntime(snap)) {
    return false;
  }
  const int64_t elapsed = esp_timer_get_time() - t0;
  fastBootLoadUs = elapsed > 0 ? (uint32_t)elapsed : 1u;
  fastBootUsed = true;
  fastBootSnapshotReady = true;
  __atomic_store_n(&fastBootDirty, false, __ATOMIC_RELEASE);
  return true;
}

static bool fastBootSaveCurrent() {
  if (vehicleProfileSetupMode || vehicleProfileNvsError || !p4CanGpioValid) {
    return false;
  }
  FastBootSnapshot snap;
  fastBootCaptureFromRuntime(snap);

  nvs_handle_t handle;
  if (nvs_open(FAST_BOOT_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
    return false;
  }
  const esp_err_t setErr = P4_CAN_DIAG_NVS_WRITE(
      1, nvs_set_blob(handle, FAST_BOOT_NVS_KEY, &snap, sizeof(snap)));
  const esp_err_t commitErr = (setErr == ESP_OK)
      ? P4_CAN_DIAG_NVS_WRITE(1, nvs_commit(handle))
      : setErr;
  nvs_close(handle);
  const bool ok = (setErr == ESP_OK && commitErr == ESP_OK);
  if (ok) {
    fastBootSnapshotReady = true;
    __atomic_store_n(&fastBootDirty, false, __ATOMIC_RELEASE);
  }
  return ok;
}

static bool fastBootInvalidate() {
  __atomic_store_n(&fastBootDirty, false, __ATOMIC_RELEASE);
  fastBootSnapshotReady = false;
  nvs_handle_t handle;
  const esp_err_t openErr = nvs_open(FAST_BOOT_NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (openErr == ESP_ERR_NVS_NOT_FOUND) return true;
  if (openErr != ESP_OK) return false;
  const esp_err_t eraseErr = P4_CAN_DIAG_NVS_WRITE(1, nvs_erase_key(handle, FAST_BOOT_NVS_KEY));
  const esp_err_t commitErr = (eraseErr == ESP_OK)
      ? P4_CAN_DIAG_NVS_WRITE(1, nvs_commit(handle))
      : ESP_OK;
  nvs_close(handle);
  return (eraseErr == ESP_OK || eraseErr == ESP_ERR_NVS_NOT_FOUND) && commitErr == ESP_OK;
}

// Called periodically from webTask outside canTxBarrierMutex.
static void fastBootService() {
  if (!__atomic_load_n(&fastBootDirty, __ATOMIC_ACQUIRE)) return;
  if (canMaintenanceActive()) return;
  (void)fastBootSaveCurrent();
}
