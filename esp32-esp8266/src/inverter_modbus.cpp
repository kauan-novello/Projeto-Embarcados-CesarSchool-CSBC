#include "inverter_modbus.h"
#include "config.h"
#include "logger.h"
#include "modbus_rtu.h"
#include "sungrow_registers.h"
#include <Arduino.h>

static HardwareSerial &rs485 = Serial1;

void inverterSetup() {
  pinMode(PIN_RS485_DE, OUTPUT);
  digitalWrite(PIN_RS485_DE, LOW);
  rs485.begin(MODBUS_BAUD, SERIAL_8N1, PIN_RS485_RX, PIN_RS485_TX);
}

static size_t transact(const uint8_t *request, size_t requestLen, uint8_t *response, size_t expected) {
  while (rs485.available()) rs485.read();
  digitalWrite(PIN_RS485_DE, HIGH);
  rs485.write(request, requestLen);
  rs485.flush();
  digitalWrite(PIN_RS485_DE, LOW);

  size_t len = 0;
  const unsigned long startedAt = millis();
  unsigned long lastByteAt = startedAt;
  while (millis() - startedAt < MODBUS_TIMEOUT_MS && len < expected) {
    if (rs485.available()) {
      response[len++] = (uint8_t)rs485.read();
      lastByteAt = millis();
      if (len == 5 && (response[1] & 0x80)) break;
    } else if (len > 0 && millis() - lastByteAt > MODBUS_FRAME_GAP_MS) {
      break;
    } else {
      delay(1);
    }
  }
  return len;
}

InverterReadings inverterRead() {
  InverterReadings r = {};
  r.valid = false;

  uint8_t request[MODBUS_REQUEST_LEN];
  modbusBuildReadInput(request, MODBUS_SLAVE_ID, SUNGROW_BLOCK_START, SUNGROW_BLOCK_COUNT);

  uint8_t response[256];
  const size_t expected = modbusResponseLen(SUNGROW_BLOCK_COUNT);
  const size_t len = transact(request, sizeof(request), response, expected);

  uint16_t block[SUNGROW_BLOCK_COUNT];
  const int status = modbusParseReadInputResponse(response, len, MODBUS_SLAVE_ID, SUNGROW_BLOCK_COUNT, block);
  if (status != 0) {
    if (len == 0) {
      logPrintf("Inversor não respondeu no RS485 (escravo %u).\n", MODBUS_SLAVE_ID);
    } else if (status > 0) {
      logPrintf("Inversor devolveu exceção Modbus %d.\n", status);
    } else {
      logPrintf("Resposta Modbus inválida (%u bytes, erro %d).\n", (unsigned)len, status);
    }
    return r;
  }

  r.dailyYieldWh = block[sungrowIndex(SUNGROW_REG_DAILY_YIELD)] * 100.0f;
  r.totalYieldWh = sungrowU32(block, SUNGROW_REG_TOTAL_YIELD) * 1000.0f;
  r.internalTempC = (int16_t)block[sungrowIndex(SUNGROW_REG_INTERNAL_TEMP)] / 10.0f;
  for (uint8_t i = 0; i < SUNGROW_MPPT_COUNT; i++) {
    r.mpptVoltageV[i] = block[sungrowIndex(SUNGROW_REG_MPPT1_VOLTAGE) + i * 2] / 10.0f;
    r.mpptCurrentA[i] = block[sungrowIndex(SUNGROW_REG_MPPT1_VOLTAGE) + i * 2 + 1] / 10.0f;
  }
  r.dcPowerW = (float)sungrowU32(block, SUNGROW_REG_TOTAL_DC_POWER);
  r.powerW = (float)sungrowU32(block, SUNGROW_REG_TOTAL_ACTIVE_POWER);
  r.gridFrequencyHz = block[sungrowIndex(SUNGROW_REG_GRID_FREQUENCY)] / 10.0f;
  r.statusCode = block[sungrowIndex(SUNGROW_REG_WORK_STATE)];
  r.valid = true;
  return r;
}
