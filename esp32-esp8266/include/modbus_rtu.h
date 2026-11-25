#pragma once

#include <stddef.h>
#include <stdint.h>

static const uint8_t MODBUS_FC_READ_INPUT = 0x04;
static const uint8_t MODBUS_EX_ILLEGAL_FUNCTION = 0x01;
static const uint8_t MODBUS_EX_ILLEGAL_ADDRESS = 0x02;
static const size_t MODBUS_REQUEST_LEN = 8;
static const uint16_t MODBUS_MAX_READ = 125;

uint16_t modbusCrc16(const uint8_t *data, size_t len);
bool modbusCrcOk(const uint8_t *frame, size_t len);

size_t modbusBuildReadInput(uint8_t *out, uint8_t slave, uint16_t start, uint16_t count);
bool modbusParseReadInput(const uint8_t *frame, size_t len, uint8_t *slave, uint16_t *start, uint16_t *count);

size_t modbusResponseLen(uint16_t count);
size_t modbusBuildReadInputResponse(uint8_t *out, uint8_t slave, const uint16_t *regs, uint16_t count);
size_t modbusBuildException(uint8_t *out, uint8_t slave, uint8_t function, uint8_t code);

int modbusParseReadInputResponse(const uint8_t *frame, size_t len, uint8_t slave, uint16_t count, uint16_t *regs);
