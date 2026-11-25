#include <Arduino.h>
#include <string.h>
#include <unity.h>

#include "../../src/modbus_rtu.cpp"
#include "sungrow_registers.h"

void setUp() {}
void tearDown() {}

static void test_request_matches_reference_frame() {
  uint8_t req[MODBUS_REQUEST_LEN];
  modbusBuildReadInput(req, 1, 0, 10);
  const uint8_t expected[] = {0x01, 0x04, 0x00, 0x00, 0x00, 0x0A, 0x70, 0x0D};
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, req, sizeof(expected));
}

static void test_sungrow_block_request_round_trip() {
  uint8_t req[MODBUS_REQUEST_LEN];
  modbusBuildReadInput(req, 1, SUNGROW_BLOCK_START, SUNGROW_BLOCK_COUNT);
  uint8_t slave;
  uint16_t start, count;
  TEST_ASSERT_TRUE(modbusParseReadInput(req, sizeof(req), &slave, &start, &count));
  TEST_ASSERT_EQUAL(1, slave);
  TEST_ASSERT_EQUAL(5002, start);
  TEST_ASSERT_EQUAL(36, count);
}

static void test_response_decodes_u32_low_word_first_and_signed_temp() {
  uint16_t block[SUNGROW_BLOCK_COUNT] = {};
  sungrowSetU32(block, SUNGROW_REG_TOTAL_ACTIVE_POWER, 29123);
  sungrowSetU32(block, SUNGROW_REG_TOTAL_YIELD, 70000);
  block[sungrowIndex(SUNGROW_REG_INTERNAL_TEMP)] = (uint16_t)(int16_t)-55;

  uint8_t resp[256];
  const size_t len = modbusBuildReadInputResponse(resp, 1, block, SUNGROW_BLOCK_COUNT);
  TEST_ASSERT_EQUAL(modbusResponseLen(SUNGROW_BLOCK_COUNT), len);

  uint16_t out[SUNGROW_BLOCK_COUNT];
  TEST_ASSERT_EQUAL(0, modbusParseReadInputResponse(resp, len, 1, SUNGROW_BLOCK_COUNT, out));
  TEST_ASSERT_EQUAL_UINT32(29123, sungrowU32(out, SUNGROW_REG_TOTAL_ACTIVE_POWER));
  TEST_ASSERT_EQUAL_UINT32(70000, sungrowU32(out, SUNGROW_REG_TOTAL_YIELD));
  TEST_ASSERT_EQUAL(-55, (int16_t)out[sungrowIndex(SUNGROW_REG_INTERNAL_TEMP)]);
}

static void test_corrupted_or_truncated_response_is_rejected() {
  uint16_t block[SUNGROW_BLOCK_COUNT] = {};
  uint8_t resp[256];
  const size_t len = modbusBuildReadInputResponse(resp, 1, block, SUNGROW_BLOCK_COUNT);
  uint16_t out[SUNGROW_BLOCK_COUNT];
  TEST_ASSERT_EQUAL(-1, modbusParseReadInputResponse(resp, len - 1, 1, SUNGROW_BLOCK_COUNT, out));
  resp[10] ^= 0x01;
  TEST_ASSERT_EQUAL(-1, modbusParseReadInputResponse(resp, len, 1, SUNGROW_BLOCK_COUNT, out));
}

static void test_exception_code_is_returned() {
  uint8_t resp[8];
  const size_t len = modbusBuildException(resp, 1, MODBUS_FC_READ_INPUT, MODBUS_EX_ILLEGAL_ADDRESS);
  uint16_t out[SUNGROW_BLOCK_COUNT];
  TEST_ASSERT_EQUAL(MODBUS_EX_ILLEGAL_ADDRESS, modbusParseReadInputResponse(resp, len, 1, SUNGROW_BLOCK_COUNT, out));
}

static void test_response_from_other_slave_is_rejected() {
  uint16_t block[SUNGROW_BLOCK_COUNT] = {};
  uint8_t resp[256];
  const size_t len = modbusBuildReadInputResponse(resp, 2, block, SUNGROW_BLOCK_COUNT);
  uint16_t out[SUNGROW_BLOCK_COUNT];
  TEST_ASSERT_EQUAL(-2, modbusParseReadInputResponse(resp, len, 1, SUNGROW_BLOCK_COUNT, out));
}

void setup() {
  delay(2000);
  UNITY_BEGIN();
  RUN_TEST(test_request_matches_reference_frame);
  RUN_TEST(test_sungrow_block_request_round_trip);
  RUN_TEST(test_response_decodes_u32_low_word_first_and_signed_temp);
  RUN_TEST(test_corrupted_or_truncated_response_is_rejected);
  RUN_TEST(test_exception_code_is_returned);
  RUN_TEST(test_response_from_other_slave_is_rejected);
  UNITY_END();
}

void loop() {}
