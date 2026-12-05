#include <Arduino.h>

#include "bl.h"
#include "esp_ota_ops.h"
#include "power.h"
#include "qa.h"

#ifdef SPEAKER_TEST_ON_BOOT
#include "esp_sleep.h"
#include <misc/speaker.h>
#endif

#ifdef BOARD_TRMNL_X
#include "display.h"
#include "esp_sleep.h"
#include "filesystem.h"
#include "logo_medium.h"
#include "message_screens.h"
#include "modem.h"
#include "panel_power_check.h"

// TRMNL X setup (quite different from OG)
void setup() {
#ifndef NO_QA

  bool isShipped = checkIfAlreadyShipped();
  if (!isShipped) {
    bool shipmentStarted = checkIfShipmentStarted();

    display_init();

    if (shipmentStarted && power().usbStatus() == UsbStatus::CONNECTED) {
      // USB connected (e.g. battery died in transit and USB revived the device)
      enter_shipment_sleep();
      saveShipmentDone();
      ESP.restart();
    } else {
      filesystem_init();

      Serial.begin(115200);
      bool modemFlashed = checkIfModemFlashed();

      if (!modemFlashed) {
        Serial.println("[MODEM] Resetting modem...");
        modem_reset_target();
        delay(500);  // let modem reach bootloader

        display_show_msg(const_cast<uint8_t *>(logo_medium), MODEM_FLASHING);

        Modem modem(115200);
        String flashError;
        if (modem.flashFromFile("/system/factory_ESP32C5-4MB.bin", flashError)) {
          Serial.println("[MODEM] Factory flash complete.");
          saveModemFlashed();
        } else {
          Serial.println("[MODEM] Factory flash FAILED.");
          display_show_msg(const_cast<uint8_t *>(logo_medium), MODEM_FLASH_FAILED, flashError.c_str());
          delay(5000);
        }
      } else {
        Serial.println("[MODEM] Already flashed, skipping...");
      }
      bool panelPowerPassed = checkPanelPower();
      Serial.printf("[PANEL] Power check %s\n", panelPowerPassed ? "passed" : "FAILED");
      if (!panelPowerPassed) {
        display_sleep();
        esp_deep_sleep_start(); // never ships; a reset runs the check again
      }
      // enableShipmentMode() will block until charger is connected
      enableShipmentMode();

      // Charger detected, save shipment status to preferences
      saveShipmentDone();
      ESP.restart();
    }
  }
#endif // NO_QA

  bl_init();
}
#else // TRMNL OG setup()
void setup() {

  bool testPassed = checkIfAlreadyPassed();
  if (!testPassed) {
    startQA();
  }
  esp_ota_mark_app_valid_cancel_rollback();
#ifdef SPEAKER_TEST_ON_BOOT
  // Test build: chime once after power-on or reset, not on the timed wakes.
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED) {
    const SpeakerNote chime[] = {{1047, 120}, {0, 60}, {1568, 160}};
    speaker_play(chime, sizeof(chime) / sizeof(chime[0]));
  }
#endif
  bl_init();
}
#endif // !BOARD_TRMNL_X

void loop() { bl_process(); }
