#include "modbus_rtu.h"

uint16_t modbusCrc16(const uint8_t *data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; bit++) {
      crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
    }
  }
  return crc;
}

static size_t appendCrc(uint8_t *frame, size_t len) {
  const uint16_t crc = modbusCrc16(frame, len);
  frame[len] = crc & 0xFF;
  frame[len + 1] = crc >> 8;
  return len + 2;
}

bool modbusCrcOk(const uint8_t *frame, size_t len) {
  if (len < 4) return false;
  const uint16_t crc = modbusCrc16(frame, len - 2);
  return frame[len - 2] == (crc & 0xFF) && frame[len - 1] == (crc >> 8);
}

size_t modbusBuildReadInput(uint8_t *out, uint8_t slave, uint16_t start, uint16_t count) {
  out[0] = slave;
  out[1] = MODBUS_FC_READ_INPUT;
  out[2] = start >> 8;
  out[3] = start & 0xFF;
  out[4] = count >> 8;
  out[5] = count & 0xFF;
  return appendCrc(out, 6);
}

bool modbusParseReadInput(const uint8_t *frame, size_t len, uint8_t *slave, uint16_t *start, uint16_t *count) {
  if (len != MODBUS_REQUEST_LEN || !modbusCrcOk(frame, len)) return false;
  *slave = frame[0];
  *start = (uint16_t)(frame[2] << 8 | frame[3]);
  *count = (uint16_t)(frame[4] << 8 | frame[5]);
  return true;
}

size_t modbusResponseLen(uint16_t count) {
  return 3 + count * 2 + 2;
}

size_t modbusBuildReadInputResponse(uint8_t *out, uint8_t slave, const uint16_t *regs, uint16_t count) {
  out[0] = slave;
  out[1] = MODBUS_FC_READ_INPUT;
  out[2] = (uint8_t)(count * 2);
  for (uint16_t i = 0; i < count; i++) {
    out[3 + i * 2] = regs[i] >> 8;
    out[4 + i * 2] = regs[i] & 0xFF;
  }
  return appendCrc(out, 3 + count * 2);
}

size_t modbusBuildException(uint8_t *out, uint8_t slave, uint8_t function, uint8_t code) {
  out[0] = slave;
  out[1] = function | 0x80;
  out[2] = code;
  return appendCrc(out, 3);
}

int modbusParseReadInputResponse(const uint8_t *frame, size_t len, uint8_t slave, uint16_t count, uint16_t *regs) {
  if (len == 5 && frame[0] == slave && frame[1] == (MODBUS_FC_READ_INPUT | 0x80) && modbusCrcOk(frame, len)) {
    return frame[2];
  }
  if (len != modbusResponseLen(count) || !modbusCrcOk(frame, len)) return -1;
  if (frame[0] != slave || frame[1] != MODBUS_FC_READ_INPUT || frame[2] != count * 2) return -2;
  for (uint16_t i = 0; i < count; i++) {
    regs[i] = (uint16_t)(frame[3 + i * 2] << 8 | frame[4 + i * 2]);
  }
  return 0;
}
