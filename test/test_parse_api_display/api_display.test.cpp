#include <api_response_parsing.h>
#include <bmp.h>
#include <unity.h>

void assert_response_equal(ApiDisplayResponse expected, ApiDisplayResponse actual) {
  TEST_ASSERT_EQUAL(expected.outcome, actual.outcome);
  TEST_ASSERT_EQUAL_STRING(expected.image_url.c_str(), actual.image_url.c_str());
  TEST_ASSERT_EQUAL(expected.update_firmware, actual.update_firmware);
  TEST_ASSERT_EQUAL_STRING(expected.firmware_url.c_str(), actual.firmware_url.c_str());
  TEST_ASSERT_EQUAL_UINT64(expected.refresh_rate, actual.refresh_rate);
  TEST_ASSERT_EQUAL(expected.reset_firmware, actual.reset_firmware);
  TEST_ASSERT_EQUAL(expected.missing_clock_fix, actual.missing_clock_fix);
  TEST_ASSERT_EQUAL(expected.special_function, actual.special_function);
  TEST_ASSERT_EQUAL_STRING(expected.action.c_str(), actual.action.c_str());
}

void test_parseResponse_apiDisplay_success(void) {
  String input =
    "{\"status\":200,\"image_url\":\"http://example.com/"
    "foo.bmp\",\"filename\":\"empty_state\",\"update_firmware\":true,\"firmware_url\":\"https://example.com/"
    "firmware.bin\",\"refresh_rate\":123456,\"reset_firmware\":true,\"special_function\":\"identify\",\"action\":"
    "\"special_action\",\"missing_clock_fix\":true}";

  ApiDisplayResponse expected = {
      .outcome = ApiDisplayOutcome::Ok,
      .image_url = "http://example.com/foo.bmp",
      .filename = "empty_state",
      .update_firmware = true,
      .firmware_url = "https://example.com/firmware.bin",
      .refresh_rate = 123456,
      .missing_clock_fix = true,
      .reset_firmware = true,
      .special_function = SPECIAL_FUNCTION::SF_IDENTIFY,
      .action = "special_action"};

  assert_response_equal(expected, parseResponse_apiDisplay(input));
}

void test_parseResponse_apiDisplay_deserializationError(void) {
  String input = "invalid json";

  ApiDisplayResponse expected = {.outcome = ApiDisplayOutcome::DeserializationError};

  assert_response_equal(expected, parseResponse_apiDisplay(input));
}

void test_parseResponse_apiDisplay_missing_fields(void) {
  String input = "{}";

  ApiDisplayResponse expected = {
      .outcome = ApiDisplayOutcome::Ok,
      .image_url = "",
      .update_firmware = false,
      .firmware_url = "",
      .refresh_rate = 0,
      .missing_clock_fix = false,
      .reset_firmware = false,
      .special_function = SPECIAL_FUNCTION::SF_NONE,
      .action = ""};

  assert_response_equal(expected, parseResponse_apiDisplay(input));
}

void test_parseResponse_apiDisplay_treats_unknown_sf_as_none(void) {
  String input = "{\"status\":200,\"image_url\":\"http://example.com/"
                 "foo.bmp\",\"update_firmware\":true,\"firmware_url\":\"https://example.com/"
                 "firmware.bin\",\"refresh_rate\":123456,\"reset_firmware\":true,\"special_function\":\"unknown-"
                 "string\",\"action\":\"special_action\"}";

  auto parsed = parseResponse_apiDisplay(input);
  TEST_ASSERT_EQUAL(parsed.special_function, SPECIAL_FUNCTION::SF_NONE);
}

void test_parseResponse_apiDisplay_reads_power_good_timeout(void) {
  String input = "{\"status\":200,\"power_good_timeout\":7500}";

  TEST_ASSERT_EQUAL_UINT32(7500, parseResponse_apiDisplay(input).power_good_timeout);
}

void test_parseResponse_apiDisplay_power_good_timeout_defaults_to_zero(void) {
  String input = "{\"status\":200}";

  TEST_ASSERT_EQUAL_UINT32(0, parseResponse_apiDisplay(input).power_good_timeout);
}

void setUp(void) {
  // set stuff up here
}

void tearDown(void) {
  // clean stuff up here
}

void test_parseResponse_apiDisplay_no_sound_by_default(void) {
  String input = "{\"status\":0,\"image_url\":\"http://example.com/foo.png\"}";
  TEST_ASSERT_EQUAL_UINT8(0, parseResponse_apiDisplay(input).sound_count);
}

void test_parseResponse_apiDisplay_reads_sound_notes(void) {
  String input = "{\"status\":0,\"sound\":[{\"hz\":1047,\"ms\":120},{\"hz\":0,\"ms\":60},"
                 "{\"hz\":1568,\"ms\":160}]}";
  ApiDisplayResponse r = parseResponse_apiDisplay(input);
  TEST_ASSERT_EQUAL_UINT8(3, r.sound_count);
  TEST_ASSERT_EQUAL_UINT16(1047, r.sound[0].hz);
  TEST_ASSERT_EQUAL_UINT16(120, r.sound[0].ms);
  TEST_ASSERT_EQUAL_UINT16(0, r.sound[1].hz);
  TEST_ASSERT_EQUAL_UINT16(60, r.sound[1].ms);
  TEST_ASSERT_EQUAL_UINT16(1568, r.sound[2].hz);
}

void test_parseResponse_apiDisplay_limits_sound(void) {
  String input = "{\"sound\":[{\"hz\":20000,\"ms\":9000},{\"hz\":500,\"ms\":0},"
                 "{\"hz\":1,\"ms\":1},{\"hz\":2,\"ms\":1},{\"hz\":3,\"ms\":1},{\"hz\":4,\"ms\":1},"
                 "{\"hz\":5,\"ms\":1},{\"hz\":6,\"ms\":1},{\"hz\":7,\"ms\":1},{\"hz\":8,\"ms\":1}]}";
  ApiDisplayResponse r = parseResponse_apiDisplay(input);
  TEST_ASSERT_EQUAL_UINT8(API_SOUND_MAX_NOTES, r.sound_count); // 8 kept, the rest ignored
  TEST_ASSERT_EQUAL_UINT16(0, r.sound[0].hz);                    // too high: a pause
  TEST_ASSERT_EQUAL_UINT16(API_SOUND_MAX_NOTE_MS, r.sound[0].ms); // too long: cut
  TEST_ASSERT_EQUAL_UINT16(1, r.sound[1].hz);                     // the 0 ms note was skipped
}

void test_parseResponse_apiDisplay_sound_pitch_limit(void) {
  String input = "{\"sound\":[{\"hz\":4000,\"ms\":100},{\"hz\":4001,\"ms\":100}]}";
  ApiDisplayResponse r = parseResponse_apiDisplay(input);
  TEST_ASSERT_EQUAL_UINT16(4000, r.sound[0].hz); // the highest pitch is kept
  TEST_ASSERT_EQUAL_UINT16(0, r.sound[1].hz);    // above it: a pause
}

void process() {
  UNITY_BEGIN();
  RUN_TEST(test_parseResponse_apiDisplay_success);
  RUN_TEST(test_parseResponse_apiDisplay_deserializationError);
  RUN_TEST(test_parseResponse_apiDisplay_treats_unknown_sf_as_none);
  RUN_TEST(test_parseResponse_apiDisplay_missing_fields);
  RUN_TEST(test_parseResponse_apiDisplay_reads_power_good_timeout);
  RUN_TEST(test_parseResponse_apiDisplay_power_good_timeout_defaults_to_zero);
  RUN_TEST(test_parseResponse_apiDisplay_no_sound_by_default);
  RUN_TEST(test_parseResponse_apiDisplay_reads_sound_notes);
  RUN_TEST(test_parseResponse_apiDisplay_limits_sound);
  RUN_TEST(test_parseResponse_apiDisplay_sound_pitch_limit);
  UNITY_END();
}

int main(int argc, char **argv) {
  process();
  return 0;
}