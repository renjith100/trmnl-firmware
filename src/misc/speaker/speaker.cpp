// Speaker for the Waveshare ESP32-S3-ePaper-3.97 board.
//
// The board has no simple buzzer. Sound goes: ESP32-S3 --I2S--> ES8311 sound
// chip --> NS4150B amplifier --> small speaker. The ES8311 is set up over I2C
// (the same two wires as the AXP2101 battery/power chip), the tone itself is
// sent as audio samples over I2S, and GPIO39 switches the amplifier on and off.
// Pins and addresses come from Waveshare's board (as used by FolloUp).

#include <misc/speaker.h>

#ifdef BOARD_WAVESHARE_397

#include <Arduino.h>
#include <Wire.h>
#include <driver/i2s.h>
#include <math.h>
#include <trmnl_log.h>

namespace {

constexpr uint8_t PMIC_ADDR = 0x34;  // AXP2101 power chip
constexpr uint8_t CODEC_ADDR = 0x18; // ES8311 sound chip
constexpr int PIN_SDA = 41;
constexpr int PIN_SCL = 42;
constexpr int PIN_MCLK = 13;
constexpr int PIN_BCLK = 14;
constexpr int PIN_WS = 47;
constexpr int PIN_DOUT = 48;
constexpr int PIN_PA = 39; // amplifier on/off, high = on

constexpr uint32_t SAMPLE_RATE = 16000;
constexpr i2s_port_t PORT = I2S_NUM_0;
constexpr float AMPLITUDE = 0.5f; // of full scale
constexpr uint32_t FADE_MS = 5;   // soft start/stop, avoids clicks
constexpr int DMA_BUF_COUNT = 4;
constexpr int DMA_BUF_LEN = 256; // frames per buffer
// Silence written after the last note pushes it all the way through the DMA queue
// before the amplifier goes off (4 x 256 frames at 16 kHz = 64 ms), plus a margin.
constexpr uint32_t FLUSH_MS = DMA_BUF_COUNT * DMA_BUF_LEN * 1000 / SAMPLE_RATE + 16;

bool writeReg(uint8_t addr, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

int readReg(uint8_t addr, uint8_t reg) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom(addr, (uint8_t)1) != 1) return -1;
  return Wire.read();
}

// The sound chip is powered from the AXP2101's ALDO lines. FolloUp switched on
// ALDO1..3 at 3.3 V; switch on any that are off, leave the rest alone.
// Returns the bits it switched on, so powerOffAudioRails() can undo exactly those.
uint8_t powerOnAudioRails() {
  int ldoOn = readReg(PMIC_ADDR, 0x90); // LDO on/off control
  Log_info("speaker: AXP2101 LDO control 0x90 = 0x%02x", ldoOn);
  if (ldoOn < 0) return 0;
  const uint8_t aldo1to3 = 0x07;
  const uint8_t missing = aldo1to3 & ~ldoOn;
  if (!missing) return 0;
  for (uint8_t reg = 0x92; reg <= 0x94; reg++) { // ALDO1..3 voltage
    if (missing & (1 << (reg - 0x92))) writeReg(PMIC_ADDR, reg, 0x1C); // 3.3 V
  }
  writeReg(PMIC_ADDR, 0x90, ldoOn | aldo1to3);
  delay(10);
  Log_info("speaker: switched on ALDO bits 0x%02x", missing);
  return missing;
}

// Switches off the ALDO lines powerOnAudioRails() switched on; leaves the others.
void powerOffAudioRails(uint8_t switchedOn) {
  if (!switchedOn) return;
  int ldoOn = readReg(PMIC_ADDR, 0x90);
  if (ldoOn < 0) return;
  writeReg(PMIC_ADDR, 0x90, ldoOn & ~switchedOn);
  Log_info("speaker: switched off ALDO bits 0x%02x again", switchedOn);
}

// ES8311 as I2S slave, MCLK = 256 x 16 kHz from the ESP32, 16-bit I2S,
// DAC (playback) only. Register values from Espressif's es8311 driver.
bool codecStart() {
  bool ok = writeReg(CODEC_ADDR, 0x00, 0x1F); // reset
  if (!ok) {
    Log_error("speaker: ES8311 not answering at 0x%02x", CODEC_ADDR);
    return false;
  }
  delay(20);
  writeReg(CODEC_ADDR, 0x00, 0x00);
  writeReg(CODEC_ADDR, 0x00, 0x80); // power on, slave mode
  writeReg(CODEC_ADDR, 0x01, 0x3F); // all clocks on, MCLK from pin
  // Clock dividers for MCLK 4.096 MHz, 16 kHz
  writeReg(CODEC_ADDR, 0x02, 0x00);
  writeReg(CODEC_ADDR, 0x05, 0x00);
  writeReg(CODEC_ADDR, 0x03, 0x10);
  writeReg(CODEC_ADDR, 0x04, 0x20);
  writeReg(CODEC_ADDR, 0x07, 0x00);
  writeReg(CODEC_ADDR, 0x08, 0xFF);
  writeReg(CODEC_ADDR, 0x06, 0x03);
  // 16-bit standard I2S in and out
  writeReg(CODEC_ADDR, 0x09, 0x0C);
  writeReg(CODEC_ADDR, 0x0A, 0x0C);
  // Power up the analog side and the DAC, route it to the output
  writeReg(CODEC_ADDR, 0x0D, 0x01);
  writeReg(CODEC_ADDR, 0x0E, 0x02);
  writeReg(CODEC_ADDR, 0x12, 0x00);
  writeReg(CODEC_ADDR, 0x13, 0x10);
  writeReg(CODEC_ADDR, 0x1C, 0x6A);
  writeReg(CODEC_ADDR, 0x37, 0x08); // bypass DAC equalizer
  writeReg(CODEC_ADDR, 0x32, 0xBF); // DAC volume 0 dB
  writeReg(CODEC_ADDR, 0x31, 0x00); // unmute
  return true;
}

void codecStop() {
  writeReg(CODEC_ADDR, 0x31, 0x60); // mute
  writeReg(CODEC_ADDR, 0x32, 0x00); // volume off
  writeReg(CODEC_ADDR, 0x12, 0x02); // DAC off
  writeReg(CODEC_ADDR, 0x0D, 0xFC); // analog off
  writeReg(CODEC_ADDR, 0x00, 0x00);
  writeReg(CODEC_ADDR, 0x01, 0x00); // clocks off
}

bool i2sStart() {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = SAMPLE_RATE;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.dma_buf_count = DMA_BUF_COUNT;
  cfg.dma_buf_len = DMA_BUF_LEN;
  cfg.tx_desc_auto_clear = true;
  cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  if (i2s_driver_install(PORT, &cfg, 0, nullptr) != ESP_OK) {
    Log_error("speaker: I2S driver install failed");
    return false;
  }
  i2s_pin_config_t pins = {};
  pins.mck_io_num = PIN_MCLK;
  pins.bck_io_num = PIN_BCLK;
  pins.ws_io_num = PIN_WS;
  pins.data_out_num = PIN_DOUT;
  pins.data_in_num = I2S_PIN_NO_CHANGE;
  if (i2s_set_pin(PORT, &pins) != ESP_OK) {
    Log_error("speaker: I2S pins failed");
    i2s_driver_uninstall(PORT);
    return false;
  }
  return true;
}

// Writes one note (or pause) as stereo 16-bit samples.
void writeNote(uint16_t hz, uint32_t ms) {
  const uint32_t total = SAMPLE_RATE * ms / 1000;
  const uint32_t fade = SAMPLE_RATE * FADE_MS / 1000;
  int16_t buf[2 * 128];
  uint32_t n = 0;
  while (n < total) {
    size_t frames = 0;
    for (; frames < 128 && n < total; frames++, n++) {
      float s = 0;
      if (hz) {
        float env = 1.0f;
        if (n < fade) env = (float)n / fade;
        else if (total - n < fade) env = (float)(total - n) / fade;
        s = AMPLITUDE * env * sinf(2.0f * (float)M_PI * hz * n / SAMPLE_RATE);
      }
      int16_t v = (int16_t)(s * 32767);
      buf[2 * frames] = v;
      buf[2 * frames + 1] = v;
    }
    size_t written = 0;
    i2s_write(PORT, buf, frames * 2 * sizeof(int16_t), &written, portMAX_DELAY);
  }
}

} // namespace

void speaker_play(const SpeakerNote *notes, size_t count) {
  if (!notes || count == 0) return;
  if (count > SPEAKER_MAX_NOTES) count = SPEAKER_MAX_NOTES;

  Wire.begin(PIN_SDA, PIN_SCL);
  const uint8_t railsSwitchedOn = powerOnAudioRails();
  if (!i2sStart()) { // MCLK must run before the codec is set up
    powerOffAudioRails(railsSwitchedOn);
    return;
  }
  if (!codecStart()) {
    i2s_driver_uninstall(PORT);
    powerOffAudioRails(railsSwitchedOn);
    return;
  }

  pinMode(PIN_PA, OUTPUT);
  digitalWrite(PIN_PA, HIGH);
  delay(10);

  uint32_t played = 0;
  for (size_t i = 0; i < count && played < SPEAKER_MAX_TOTAL_MS; i++) {
    uint32_t ms = notes[i].ms;
    if (played + ms > SPEAKER_MAX_TOTAL_MS) ms = SPEAKER_MAX_TOTAL_MS - played;
    writeNote(notes[i].hz, ms);
    played += ms;
  }
  writeNote(0, FLUSH_MS); // flush the last samples out of the DMA buffers

  digitalWrite(PIN_PA, LOW);
  codecStop();
  i2s_driver_uninstall(PORT);
  powerOffAudioRails(railsSwitchedOn);
  Log_info("speaker: played %u notes, %u ms", (unsigned)count, (unsigned)played);
}

#else

void speaker_play(const SpeakerNote *, size_t) {}

#endif // BOARD_WAVESHARE_397
