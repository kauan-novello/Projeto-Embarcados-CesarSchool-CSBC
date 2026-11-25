#pragma once

#include <stdint.h>

static const uint16_t SUNGROW_BLOCK_FIRST_REG = 5003;
static const uint16_t SUNGROW_BLOCK_LAST_REG = 5038;
static const uint16_t SUNGROW_BLOCK_START = SUNGROW_BLOCK_FIRST_REG - 1;
static const uint16_t SUNGROW_BLOCK_COUNT = SUNGROW_BLOCK_LAST_REG - SUNGROW_BLOCK_FIRST_REG + 1;

static const uint16_t SUNGROW_REG_DAILY_YIELD = 5003;
static const uint16_t SUNGROW_REG_TOTAL_YIELD = 5004;
static const uint16_t SUNGROW_REG_INTERNAL_TEMP = 5008;
static const uint16_t SUNGROW_REG_MPPT1_VOLTAGE = 5011;
static const uint16_t SUNGROW_REG_TOTAL_DC_POWER = 5017;
static const uint16_t SUNGROW_REG_TOTAL_ACTIVE_POWER = 5031;
static const uint16_t SUNGROW_REG_GRID_FREQUENCY = 5036;
static const uint16_t SUNGROW_REG_WORK_STATE = 5038;
static const uint8_t SUNGROW_MPPT_COUNT = 3;

static inline uint16_t sungrowIndex(uint16_t reg) {
  return reg - SUNGROW_BLOCK_FIRST_REG;
}

static inline uint32_t sungrowU32(const uint16_t *block, uint16_t reg) {
  return (uint32_t)block[sungrowIndex(reg)] | (uint32_t)block[sungrowIndex(reg) + 1] << 16;
}

static inline void sungrowSetU32(uint16_t *block, uint16_t reg, uint32_t value) {
  block[sungrowIndex(reg)] = value & 0xFFFF;
  block[sungrowIndex(reg) + 1] = value >> 16;
}
