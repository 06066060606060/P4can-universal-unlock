// Read-only v3.29.3 transport reference, extracted from vehicle_logic.h.
// Used only for differential host regression; not included in firmware.

static esp_err_t r79ApGateTransmitGuarded(
    const twai_message_t *msg, uint16_t waitMs, uint32_t expectedGeneration) {
  if (!msg) return ESP_ERR_INVALID_ARG;
  if (!canTxBarrierMutex || xSemaphoreTake(canTxBarrierMutex, 0) != pdTRUE)
    return ESP_ERR_INVALID_STATE;
  esp_err_t err = ESP_ERR_INVALID_STATE;
  if (r79ApGateGenerationSnapshot() == expectedGeneration &&
      r79FastReactiveGateOpen() && r79ApGateGenerationSnapshot() == expectedGeneration)
    {
      twai_message_t finalOut = *msg;
      r79DmsApplyFinal(finalOut.data);

      const bool visionChanged = visionControlApplyFinal(finalOut.data, VISION_CONTROL_CHASSIS_PURE);
      if (r79FastReactiveGateOpen() && r79ApGateGenerationSnapshot() == expectedGeneration)
        err = p4CanSendB(&finalOut, pdMS_TO_TICKS(waitMs));
      visionControlRecordTx(visionChanged, VISION_CONTROL_CHASSIS_PURE, err == ESP_OK);

      canBTraceRecordTx(&finalOut, err);
    }
  xSemaphoreGive(canTxBarrierMutex);
  return err;
}

static esp_err_t r79LabDirectTwaiTransmit(
    const twai_message_t *msg, uint16_t waitMs, uint32_t apGeneration) {
  if (!msg) return ESP_ERR_INVALID_ARG;
  if (canTxAdministrativeHold || !twaiReady) {
    canBTraceRecordTx(msg, ESP_ERR_INVALID_STATE);
    return ESP_ERR_INVALID_STATE;
  }
  const esp_err_t err = r79ApGateTransmitGuarded(msg, waitMs, apGeneration);
  return err;
}

static esp_err_t r79LabDirectTwaiTransmitGuarded(
    const twai_message_t *msg, uint16_t waitMs,
    const volatile uint32_t *generation, uint32_t expectedGeneration,
    uint32_t apGeneration) {
  if (!msg || !generation) return ESP_ERR_INVALID_ARG;
  if (canTxAdministrativeHold) {
    canBTraceRecordTx(msg, ESP_ERR_INVALID_STATE);
    return ESP_ERR_INVALID_STATE;
  }
  if (!canTxBarrierMutex || xSemaphoreTake(canTxBarrierMutex, 0) != pdTRUE) {
    canBTraceRecordTx(msg, ESP_ERR_INVALID_STATE);
    return ESP_ERR_INVALID_STATE;
  }
  esp_err_t err = ESP_ERR_INVALID_STATE;
  if (!canTxAdministrativeHold && twaiReady &&
      canTxCancellationGenerationSnapshot(generation) == expectedGeneration &&
      r79ApGateGenerationSnapshot() == apGeneration &&
      r79FastReactiveGateOpen() && r79ApGateGenerationSnapshot() == apGeneration)
    {
      twai_message_t finalOut = *msg;
      r79DmsApplyFinal(finalOut.data);

      const bool visionChanged = visionControlApplyFinal(finalOut.data, VISION_CONTROL_CHASSIS_PURE);
      if (r79FastReactiveGateOpen() && r79ApGateGenerationSnapshot() == apGeneration &&
          canTxCancellationGenerationSnapshot(generation) == expectedGeneration)
        err = p4CanSendB(&finalOut, pdMS_TO_TICKS(waitMs));
      visionControlRecordTx(visionChanged, VISION_CONTROL_CHASSIS_PURE, err == ESP_OK);

      canBTraceRecordTx(&finalOut, err);
    }
  xSemaphoreGive(canTxBarrierMutex);
  return err;
}

static bool r79Mode1PostMux2GenerationCurrent(uint32_t expectedGeneration) {
  return canTxCancellationGenerationSnapshot(
      &r79Mode1PostMux2Generation) == expectedGeneration;
}

static bool r79ImmediateClearTransmitQueueGuarded(uint32_t expectedApGeneration) {
  if (!canTxBarrierMutex || xSemaphoreTake(canTxBarrierMutex, 0) != pdTRUE)
    return false;
  const bool allowed = !canTxAdministrativeHold && twaiReady &&
      r79ApGateGenerationSnapshot() == expectedApGeneration &&
      r79FastReactiveGateOpen() && r79ApGateGenerationSnapshot() == expectedApGeneration;
  const bool cleared = allowed && twai_clear_transmit_queue_v2(p4CanHandleB()) == ESP_OK;
  xSemaphoreGive(canTxBarrierMutex);
  return cleared;
}

static bool r79Mode1PostMux2ClearTransmitQueueGuarded(
    uint32_t expectedGeneration) {
  if (canTxAdministrativeHold || !canTxBarrierMutex ||
      xSemaphoreTake(canTxBarrierMutex, 0) != pdTRUE) return false;
  const bool allowed = !canTxAdministrativeHold && twaiReady &&
      r79FastReactiveGateOpen() &&
      r79Mode1PostMux2GenerationCurrent(expectedGeneration);
  const bool cleared = allowed && twai_clear_transmit_queue_v2(p4CanHandleB()) == ESP_OK;
  xSemaphoreGive(canTxBarrierMutex);
  return cleared;
}

static void r79RetryCancel() {
  portENTER_CRITICAL(&r79LabMux);
  r79RetryPending = false;
  r79RetryIndex = 0;
  r79RetryOriginKind = R79LAB_TX_NONE;
  r79RetryDueMs = 0;
  r79RetryGeneration = 0u;
  portEXIT_CRITICAL(&r79LabMux);
}

static void r79RetrySchedule(
    uint8_t originKind, uint32_t now, uint32_t expectedGeneration = 0u) {
  const uint16_t delayMs = r79RetryDelayMsPure(0);
  if (!delayMs) return;
  if (!canTxBarrierMutex || xSemaphoreTake(canTxBarrierMutex, 0) != pdTRUE) return;
  const bool current = r79FastReactiveGateOpen() &&
      (originKind == R79LAB_TX_IMMEDIATE
          ? r79ApGateGenerationSnapshot() == expectedGeneration
          : r79Mode1PostMux2GenerationCurrent(expectedGeneration));
  if (!current) { xSemaphoreGive(canTxBarrierMutex); return; }
  portENTER_CRITICAL(&r79LabMux);
  r79RetryPending = true;
  r79RetryIndex = 0;
  r79RetryOriginKind = originKind;
  r79RetryDueMs = now + delayMs;
  r79RetryGeneration = expectedGeneration;
  r79RetryScheduled++;
  portEXIT_CRITICAL(&r79LabMux);
  xSemaphoreGive(canTxBarrierMutex);
}

static bool r79LabTransmitOnce(const uint8_t *stock, uint32_t now,
                               uint8_t txKind, esp_err_t *errOut,
                               uint16_t waitMs,
                               const volatile uint32_t *generation,
                               uint32_t expectedGeneration) {
  const uint32_t apGeneration = r79ApGateGenerationSnapshot();
  if (errOut) *errOut = ESP_ERR_INVALID_ARG;
  if (!stock) return false;

  const R79RuntimeStatus status = r79RuntimeStatusSnapshot(now);
  if (status.state != R79_TX_STATE_ACTIVE) {
    if (errOut) *errOut = ESP_ERR_INVALID_STATE;
    return false;
  }

  twai_message_t out = {};
  out.identifier = 0x3FD;
  out.data_length_code = 8;
  out.flags = 0;
  memcpy(out.data, stock, 8);
  if (readMuxID(out.data) != 1) return false;
  uint8_t bit18Policy;
  portENTER_CRITICAL(&r79LabMux);
  bit18Policy = r79Bit18Policy;
  portEXIT_CRITICAL(&r79LabMux);
  r79FixedApplyBitsPure(out.data, bit18Policy, r79Hw3Active());

  const esp_err_t err = generation
      ? r79LabDirectTwaiTransmitGuarded(
          &out, waitMs, generation, expectedGeneration, apGeneration)
      : r79LabDirectTwaiTransmit(&out, waitMs, apGeneration);
  if (errOut) *errOut = err;
  r79LabRecordTxResult(err == ESP_OK, out, txKind);

  portENTER_CRITICAL(&r79LabMux);
  if (err == ESP_OK) r79LabLastTxMs = now;
  portEXIT_CRITICAL(&r79LabMux);
  return err == ESP_OK;
}

static bool r79LabTransmitShadow(const uint8_t *stock, uint8_t txKind,
                                 uint32_t hardDeadlineMs,
                                 uint32_t expectedGeneration) {
  const uint32_t now = (uint32_t)millis();
  if (!r79Mode1PostMux2GenerationCurrent(expectedGeneration)) return false;
  if (r79FixedDeadlineExpiredPure(now, hardDeadlineMs)) return false;
  const uint16_t waitMs = r79FixedDeadlineWaitBudgetPure(
      now, hardDeadlineMs, R79_FIXED_FAST_WAIT_MS_PURE);
  esp_err_t err = ESP_ERR_INVALID_ARG;
  if (r79LabTransmitOnce(
          stock, now, txKind, &err, waitMs,
          &r79Mode1PostMux2Generation, expectedGeneration)) {
    r79RetryCancel();
    return true;
  }

  uint8_t priority = summonPriorityStateSnapshot(now);
  if (!summonPriorityAllowsR79FlushPure(priority)) return false;

  uint32_t retryNow = (uint32_t)millis();
  if (err == ESP_ERR_TIMEOUT &&
      !r79FixedDeadlineExpiredPure(retryNow, hardDeadlineMs) &&
      r79Mode1PostMux2GenerationCurrent(expectedGeneration) &&
      !canTxAdministrativeHold && twaiReady) {
    portENTER_CRITICAL(&r79LabMux);
    r79EmergencyQueueFlushCount++;
    portEXIT_CRITICAL(&r79LabMux);

    if (r79Mode1PostMux2ClearTransmitQueueGuarded(expectedGeneration)) {
      uint8_t latest[8] = {};
      if (!r79CopyLatestStock(latest)) memcpy(latest, stock, 8);
      esp_err_t flushRetryErr = ESP_ERR_INVALID_ARG;
      retryNow = (uint32_t)millis();
      const bool flushRetryOk =
          !r79FixedDeadlineExpiredPure(retryNow, hardDeadlineMs) &&
          r79Mode1PostMux2GenerationCurrent(expectedGeneration) &&
          r79LabTransmitOnce(
              latest, retryNow, R79LAB_TX_RETRY, &flushRetryErr,
              r79FixedDeadlineWaitBudgetPure(
                  retryNow, hardDeadlineMs, R79_FIXED_FAST_WAIT_MS_PURE),
              &r79Mode1PostMux2Generation, expectedGeneration);
      portENTER_CRITICAL(&r79LabMux);
      if (flushRetryOk) r79FlushTriggeredRetryOk++;
      else r79FlushTriggeredRetryFail++;
      portEXIT_CRITICAL(&r79LabMux);
      if (flushRetryOk) {
        r79RetryCancel();
        return true;
      }
      err = flushRetryErr;
    }
  }

  retryNow = (uint32_t)millis();
  priority = summonPriorityStateSnapshot(retryNow);
  if (summonPriorityAllowsR79FlushPure(priority) &&
      r79Mode1PostMux2GenerationCurrent(expectedGeneration) &&
      r79RuntimeStatusSnapshot(retryNow).state == R79_TX_STATE_ACTIVE &&
      r79FixedDeadlineWaitBudgetPure(
          retryNow, hardDeadlineMs, r79RetryDelayMsPure(0)) ==
          r79RetryDelayMsPure(0)) {
    r79RetrySchedule(txKind, retryNow, expectedGeneration);
  }
  return false;
}

static void r79LabRetryTick() {
  const uint32_t now = (uint32_t)millis();
  bool pending;
  uint8_t retryIndex, originKind;
  uint32_t dueMs, retryGeneration, hardDeadlineMs = 0u;
  portENTER_CRITICAL(&r79LabMux);
  pending = r79RetryPending;
  retryIndex = r79RetryIndex;
  originKind = r79RetryOriginKind;
  dueMs = r79RetryDueMs;
  retryGeneration = r79RetryGeneration;
  portEXIT_CRITICAL(&r79LabMux);
  if (!pending || (int32_t)(now - dueMs) < 0) return;
  if (originKind == R79LAB_TX_IMMEDIATE && r79ApGateGenerationSnapshot() != retryGeneration) {
    r79RetryCancel(); return;
  }

  const uint8_t priority = summonPriorityStateSnapshot(now);
  const R79RuntimeStatus runtime = r79RuntimeStatusSnapshot(now);
  if (!summonPriorityAllowsR79FlushPure(priority) ||
      runtime.state != R79_TX_STATE_ACTIVE) {
    r79RetryCancel();
    return;
  }

  if (originKind == R79LAB_TX_PERIODIC) {
    if (!r79Mode1PostMux2GenerationCurrent(retryGeneration)) {
      r79RetryCancel();
      return;
    }
    bool safe = false;
    portENTER_CRITICAL(&r79LabMux);
    safe = r79FixedQuietRetrySafePure(r79FixedQuietState, now);
    hardDeadlineMs = r79FixedQuietHardDeadlinePure(r79FixedQuietState);
    if (!safe) r79QuietGuardSkip++;
    if (!safe) {
      r79RetryPending = false;
      r79RetryIndex = 0;
      r79RetryOriginKind = R79LAB_TX_NONE;
      r79RetryDueMs = 0;
      r79RetryGeneration = 0u;
    }
    portEXIT_CRITICAL(&r79LabMux);
    if (!safe) return;
  }

  uint8_t stock[8] = {};
  if (!r79CopyLatestStock(stock)) {
    r79RetryCancel();
    return;
  }

  esp_err_t err = ESP_ERR_INVALID_ARG;
  const uint32_t attemptNow = (uint32_t)millis();
  uint16_t waitMs = R79_FIXED_FAST_WAIT_MS_PURE;
  if (originKind == R79LAB_TX_PERIODIC) {
    if (r79FixedDeadlineExpiredPure(attemptNow, hardDeadlineMs)) {
      portENTER_CRITICAL(&r79LabMux);
      r79QuietGuardSkip++;
      r79RetryPending = false;
      r79RetryIndex = 0;
      r79RetryOriginKind = R79LAB_TX_NONE;
      r79RetryDueMs = 0;
      r79RetryGeneration = 0u;
      portEXIT_CRITICAL(&r79LabMux);
      return;
    }
    waitMs = r79FixedDeadlineWaitBudgetPure(
        attemptNow, hardDeadlineMs, R79_FIXED_FAST_WAIT_MS_PURE);
  }
  portENTER_CRITICAL(&r79LabMux);
  r79LastRetryMs = attemptNow;
  portEXIT_CRITICAL(&r79LabMux);
  const bool ok = r79LabTransmitOnce(
      stock, attemptNow, R79LAB_TX_RETRY, &err, waitMs,
      originKind == R79LAB_TX_PERIODIC ? &r79Mode1PostMux2Generation : &r79ApGateGeneration,
      retryGeneration);

  if (ok) {
    portENTER_CRITICAL(&r79LabMux);
    r79RetryTxOk++;
    portEXIT_CRITICAL(&r79LabMux);
    r79RetryCancel();
    return;
  }

  const uint8_t nextIndex = (uint8_t)(retryIndex + 1U);
  const uint16_t nextDelayMs = r79RetryDelayMsPure(nextIndex);
  const uint32_t retryNow = (uint32_t)millis();
  const bool deadlineAllowsRetry = originKind != R79LAB_TX_PERIODIC ||
      r79FixedDeadlineWaitBudgetPure(
          retryNow, hardDeadlineMs, nextDelayMs) == nextDelayMs;
  if (!canTxBarrierMutex || xSemaphoreTake(canTxBarrierMutex, 0) != pdTRUE) return;
  const bool generationCurrent = r79FastReactiveGateOpen() &&
      (originKind == R79LAB_TX_PERIODIC
          ? r79Mode1PostMux2GenerationCurrent(retryGeneration)
          : r79ApGateGenerationSnapshot() == retryGeneration);
  if (!generationCurrent) { xSemaphoreGive(canTxBarrierMutex); return; }
  portENTER_CRITICAL(&r79LabMux);
  if (!r79RetryPending || r79RetryGeneration != retryGeneration) {
    portEXIT_CRITICAL(&r79LabMux); xSemaphoreGive(canTxBarrierMutex); return;
  }
  r79RetryTxFail++;
  if (nextIndex >= 3U || !deadlineAllowsRetry) {
    r79RetryExhausted++;
    r79RetryPending = false;
    r79RetryIndex = 0;
    r79RetryOriginKind = R79LAB_TX_NONE;
    r79RetryDueMs = 0;
    r79RetryGeneration = 0u;
  } else {
    r79RetryIndex = nextIndex;
    r79RetryDueMs = retryNow + nextDelayMs;
    r79RetryScheduled++;
  }
  portEXIT_CRITICAL(&r79LabMux);
  xSemaphoreGive(canTxBarrierMutex);
}

static bool r79FixedFastEcho(const twai_message_t &src) {
  if (src.data_length_code < 8 || readMuxID(src.data) != 1u) return false;
  const uint32_t apGeneration = r79ApGateGenerationSnapshot();
  const uint32_t now = (uint32_t)millis();
  if (!r79FastReactiveGateOpen()) return false;

  uint8_t bit18Policy, waitMode;
  portENTER_CRITICAL(&r79LabMux);
  bit18Policy = r79Bit18Policy;
  waitMode = r79Mode1TxWaitMode;
  portEXIT_CRITICAL(&r79LabMux);
  const uint16_t waitMs = r79Mode1TxWaitMsPure(waitMode);

  twai_message_t out = {};
  out.identifier = 0x3FD;
  out.data_length_code = 8;
  out.flags = 0;
  memcpy(out.data, src.data, 8);
  r79FixedApplyBitsPure(out.data, bit18Policy, r79Hw3Active());

  const esp_err_t err = r79ApGateTransmitGuarded(&out, waitMs, apGeneration);

  portENTER_CRITICAL(&r79LabMux);
  r79FastEchoAttempts++;
  if (err == ESP_OK) r79FastEchoTxOk++; else r79FastEchoTxFail++;
  portEXIT_CRITICAL(&r79LabMux);
  r79LabRecordTxResult(err == ESP_OK, out, R79LAB_TX_IMMEDIATE);
  r79FastReactiveRecordTxState(err, now);
  if (err == ESP_OK) {
    r79RetryCancel();
    return true;
  }

  uint8_t priority = summonPriorityStateSnapshot(now);
  esp_err_t recoveryErr = err;
  if (err == ESP_ERR_TIMEOUT && summonPriorityAllowsR79FlushPure(priority) &&
      !canTxAdministrativeHold && twaiReady) {
    if (r79ImmediateClearTransmitQueueGuarded(apGeneration)) {
      portENTER_CRITICAL(&r79LabMux);
      r79EmergencyQueueFlushCount++;
      portEXIT_CRITICAL(&r79LabMux);
      const esp_err_t retryErr = r79ApGateTransmitGuarded(
          &out, R79_FIXED_FAST_WAIT_MS_PURE, apGeneration);
      portENTER_CRITICAL(&r79LabMux);
      if (retryErr == ESP_OK) r79FlushTriggeredRetryOk++;
      else r79FlushTriggeredRetryFail++;
      portEXIT_CRITICAL(&r79LabMux);
      r79LabRecordTxResult(retryErr == ESP_OK, out, R79LAB_TX_RETRY);
      r79FastReactiveRecordTxState(retryErr, (uint32_t)millis());
      if (retryErr == ESP_OK) {
        r79RetryCancel();
        return true;
      }
      recoveryErr = retryErr;
    }
  }

  const uint32_t retryNow = (uint32_t)millis();
  priority = summonPriorityStateSnapshot(retryNow);
  if (summonPriorityAllowsR79FlushPure(priority) &&
      recoveryErr != ESP_ERR_INVALID_STATE &&
      r79FastReactiveGateOpen()) {
    r79RetrySchedule(R79LAB_TX_IMMEDIATE, retryNow, apGeneration);
  }
  // R79 claimed this stock generation even when queue admission failed; its
  // recovery/retry machinery remains the sole owner of follow-up work.
  return true;
}

static void r79FixedObserveStock(uint8_t mux, uint32_t nowMs) {
  portENTER_CRITICAL(&r79LabMux);
  const R79FixedQuietObserveResultPure result =
      r79FixedQuietObserveStockPure(
          r79FixedQuietState, mux, nowMs, r79Mode1ReinjectEnabled,
          r79Mode1DelayMs);
  if (result.armed) r79QuietArmCount++;
  if (r79RetryPending && r79RetryOriginKind == R79LAB_TX_PERIODIC) {
    r79RetryPending = false;
    r79RetryIndex = 0;
    r79RetryOriginKind = R79LAB_TX_NONE;
    r79RetryDueMs = 0;
    r79RetryGeneration = 0u;
  }
  portEXIT_CRITICAL(&r79LabMux);
}

static void r79FixedTick() {
  r79LabRetryTick();
  const uint32_t now = (uint32_t)millis();
  const R79RuntimeStatus runtime = r79RuntimeStatusSnapshot(now);
  uint8_t stock[8] = {};
  bool haveStock = false;
  uint32_t hardDeadlineMs = 0u;
  uint32_t expectedGeneration = 0u;
  R79FixedQuietActionPure action;

  portENTER_CRITICAL(&r79LabMux);
  action = r79FixedQuietStepPure(
      r79FixedQuietState, now, runtime.state == R79_TX_STATE_ACTIVE);
  if (action == R79_FIXED_QUIET_GUARD_SKIP_PURE) {
    r79QuietGuardSkip++;
  } else if (action == R79_FIXED_QUIET_FIRE_PURE) {
    haveStock = r79LabStockValid;
    if (haveStock) memcpy(stock, r79LabLastStockRaw, sizeof(stock));
    hardDeadlineMs = r79FixedQuietHardDeadlinePure(r79FixedQuietState);
    expectedGeneration = canTxCancellationGenerationSnapshot(
        &r79Mode1PostMux2Generation);
    r79QuietFireCount++;
  }
  portEXIT_CRITICAL(&r79LabMux);

  if (action != R79_FIXED_QUIET_FIRE_PURE) return;
  if (!haveStock) return;
  (void)r79LabTransmitShadow(
      stock, R79LAB_TX_PERIODIC, hardDeadlineMs, expectedGeneration);
}
