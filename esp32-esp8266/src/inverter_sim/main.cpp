#include "config.h"
#include "modbus_rtu.h"
#include "sungrow_registers.h"
#include <Arduino.h>
#include <math.h>

static const uint16_t SIM_REG_FIRST = SUNGROW_BLOCK_FIRST_REG - 3;
static const uint16_t SIM_REG_COUNT = SUNGROW_BLOCK_COUNT + 3;
static const uint16_t SIM_DEVICE_TYPE_SG36CX_P2 = 0x2C36;
static const uint16_t SIM_STATE_RUN = 0x0000;
static const uint16_t SIM_STATE_STANDBY = 0x8000;
static const float SIM_PEAK_POWER_W = 36000.0f;
static const unsigned long SIM_DAY_MS = 10UL * 60UL * 1000UL;
static const unsigned long SIM_UPDATE_MS = 1000UL;

static HardwareSerial &rs485 = Serial1;
static uint16_t regs[SIM_REG_COUNT];
static uint8_t rx[64];
static size_t rxLen = 0;
static unsigned long lastByteAt = 0;
static unsigned long lastUpdateAt = 0;
static double totalYieldKwh = 48213.0;
static unsigned long requests = 0;

static uint16_t &reg(uint16_t address) {
  return regs[address - SIM_REG_FIRST];
}

static void setU32(uint16_t address, uint32_t value) {
  reg(address) = value & 0xFFFF;
  reg(address + 1) = value >> 16;
}

static void updateRegisters() {
  const float dayPhase = (float)(millis() % SIM_DAY_MS) / SIM_DAY_MS;
  const float sun = dayPhase > 0.25f && dayPhase < 0.75f ? sinf((dayPhase - 0.25f) * 2.0f * PI) : 0.0f;
  const float noise = 0.97f + 0.06f * (float)random(0, 1000) / 1000.0f;
  const float acPowerW = SIM_PEAK_POWER_W * 0.82f * sun * noise;
  const float dcPowerW = acPowerW > 0 ? acPowerW / 0.975f : 0.0f;
  totalYieldKwh += acPowerW / 1000.0f * (SIM_UPDATE_MS / 3600000.0f) * (86400000.0f / SIM_DAY_MS);
  const float dailyKwh = SIM_PEAK_POWER_W / 1000.0f * 0.82f * 24.0f / PI * (1.0f - cosf(fminf(fmaxf(dayPhase - 0.25f, 0.0f), 0.5f) * 2.0f * PI)) / 2.0f;

  reg(5000) = SIM_DEVICE_TYPE_SG36CX_P2;
  reg(5001) = 360;
  reg(5003) = (uint16_t)(dailyKwh * 10.0f);
  setU32(5004, (uint32_t)totalYieldKwh);
  reg(5008) = (uint16_t)(int16_t)((32.0f + 18.0f * sun) * 10.0f);
  for (uint8_t i = 0; i < SUNGROW_MPPT_COUNT; i++) {
    const float voltage = sun > 0 ? 610.0f + 25.0f * i + 20.0f * sun : 0.0f;
    const float current = voltage > 0 ? dcPowerW / SUNGROW_MPPT_COUNT / voltage : 0.0f;
    reg(5011 + i * 2) = (uint16_t)(voltage * 10.0f);
    reg(5012 + i * 2) = (uint16_t)(current * 10.0f);
  }
  setU32(5017, (uint32_t)dcPowerW);
  setU32(5031, (uint32_t)acPowerW);
  reg(5036) = 600;
  reg(5038) = sun > 0 ? SIM_STATE_RUN : SIM_STATE_STANDBY;
}

static void reply(const uint8_t *frame, size_t len) {
  digitalWrite(PIN_RS485_DE, HIGH);
  rs485.write(frame, len);
  rs485.flush();
  digitalWrite(PIN_RS485_DE, LOW);
}

static void handleFrame() {
  if (rxLen < 2 || rx[0] != MODBUS_SLAVE_ID || !modbusCrcOk(rx, rxLen)) return;
  uint8_t out[256];
  if (rx[1] != MODBUS_FC_READ_INPUT) {
    reply(out, modbusBuildException(out, MODBUS_SLAVE_ID, rx[1], MODBUS_EX_ILLEGAL_FUNCTION));
    return;
  }
  uint8_t slave;
  uint16_t start, count;
  if (!modbusParseReadInput(rx, rxLen, &slave, &start, &count)) return;
  const uint16_t first = start + 1;
  if (count == 0 || count > MODBUS_MAX_READ || first < SIM_REG_FIRST || first + count > SIM_REG_FIRST + SIM_REG_COUNT) {
    reply(out, modbusBuildException(out, MODBUS_SLAVE_ID, MODBUS_FC_READ_INPUT, MODBUS_EX_ILLEGAL_ADDRESS));
    return;
  }
  reply(out, modbusBuildReadInputResponse(out, MODBUS_SLAVE_ID, &reg(first), count));
  requests++;
  Serial.printf("[%lu ms] leitura %u-%u respondida (%lu), AC %lu W\n", millis(), first, first + count - 1, requests,
                (unsigned long)reg(5031) | (unsigned long)reg(5032) << 16);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_RS485_DE, OUTPUT);
  digitalWrite(PIN_RS485_DE, LOW);
  rs485.begin(MODBUS_BAUD, SERIAL_8N1, PIN_RS485_RX, PIN_RS485_TX);
  randomSeed(esp_random());
  updateRegisters();
  Serial.printf("Inversor simulado SG36CX-P2: escravo %u, %u baud, registradores %u-%u (função 0x04)\n",
                MODBUS_SLAVE_ID, MODBUS_BAUD, SIM_REG_FIRST, SIM_REG_FIRST + SIM_REG_COUNT - 1);
}

void loop() {
  while (rs485.available()) {
    if (rxLen < sizeof(rx)) rx[rxLen++] = (uint8_t)rs485.read();
    else rs485.read();
    lastByteAt = millis();
  }
  if (rxLen > 0 && millis() - lastByteAt > MODBUS_FRAME_GAP_MS / 2) {
    handleFrame();
    rxLen = 0;
  }
  if (millis() - lastUpdateAt >= SIM_UPDATE_MS) {
    lastUpdateAt = millis();
    updateRegisters();
  }
}
