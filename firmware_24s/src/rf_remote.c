/**
 * rf_remote.c — HIRK2 KEELOQ receiver discrete-output interface.
 *
 * Hardware interface in the current SmartHub schematic:
 *   HIRK2 O/P1 (module pin 12, active-high) -> SN74LVC2G14 input 1A
 *       -> inverter output -> ESP32-S3 GPIO5 (active-LOW ON command).
 *   HIRK2 O/P2 (module pin 15, active-high) -> SN74LVC2G14 input 2A
 *       -> inverter output -> ESP32-S3 GPIO11 (active-LOW OFF command).
 *
 * U1 is powered at 3.3 V. The HIRK2 module is powered at 5 V. Do not bypass
 * the inverter or connect the receiver's 5 V-domain outputs to ESP32 GPIOs.
 * Link1 must remain open and Link2 must be grounded in the receiver socket
 * wiring to configure momentary outputs. The receiver performs KEELOQ
 * transmitter learning/code validation; this task consumes decoded outputs.
 */
#include "rf_remote.h"
#include "config.h"
#include "third_wire.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stddef.h>

static const char *TAG = "RF_REMOTE";

void rf_remote_task(void *arg)
{
    (void)arg;

    /* Establish a boot baseline. A button held during reset is not a command. */
    int on_initial = gpio_get_level(PIN_RF_ON);
    int off_initial = gpio_get_level(PIN_RF_OFF);
    vTaskDelay(pdMS_TO_TICKS(RF_REMOTE_DEBOUNCE_MS * 2U));

    int on_level = gpio_get_level(PIN_RF_ON);
    int off_level = gpio_get_level(PIN_RF_OFF);
    if (on_level < 0 || off_level < 0) {
        ESP_LOGE(TAG, "Unable to read RF input GPIOs; RF command task stopped");
        vTaskDelete(NULL);
        return;
    }

    /* SN74LVC2G14 inversion: HIGH = idle, LOW = asserted/pressed. */
    bool on_stable_active = (on_level == 0);
    bool off_stable_active = (off_level == 0);
    bool on_candidate_active = on_stable_active;
    bool off_candidate_active = off_stable_active;
    int64_t on_since = 0;
    int64_t off_since = 0;

    if ((on_initial != on_level) || (off_initial != off_level)) {
        ESP_LOGI(TAG, "RF inputs changed during boot baseline; current levels ignored until released");
    }
    ESP_LOGI(TAG,
             "HIRK2 inverted inputs ready: O/P1=GPIO%d active-LOW (ON), O/P2=GPIO%d active-LOW (OFF); boot state baselined",
             PIN_RF_ON, PIN_RF_OFF);

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(CONTROL_INPUT_POLL_MS));
        int64_t now_us = esp_timer_get_time();
        int on_raw = gpio_get_level(PIN_RF_ON);
        int off_raw = gpio_get_level(PIN_RF_OFF);
        if (on_raw < 0 || off_raw < 0) {
            ESP_LOGW(TAG, "RF input read error; ignoring sample");
            continue;
        }

        bool on_active_now = (on_raw == 0);
        bool off_active_now = (off_raw == 0);
        bool on_event = false;
        bool off_event = false;

        if (on_active_now != on_candidate_active) {
            on_candidate_active = on_active_now;
            on_since = now_us;
        } else if (on_candidate_active != on_stable_active && on_since != 0 &&
                   (now_us - on_since) >= ((int64_t)RF_REMOTE_DEBOUNCE_MS * 1000LL)) {
            on_stable_active = on_candidate_active;
            on_event = on_stable_active; /* Active transition only; release is not a command. */
            on_since = 0;
        } else if (on_since == 0 && on_candidate_active != on_stable_active) {
            on_since = now_us;
        }

        if (off_active_now != off_candidate_active) {
            off_candidate_active = off_active_now;
            off_since = now_us;
        } else if (off_candidate_active != off_stable_active && off_since != 0 &&
                   (now_us - off_since) >= ((int64_t)RF_REMOTE_DEBOUNCE_MS * 1000LL)) {
            off_stable_active = off_candidate_active;
            off_event = off_stable_active;
            off_since = 0;
        } else if (off_since == 0 && off_candidate_active != off_stable_active) {
            off_since = now_us;
        }

        /* OFF wins if both commands overlap. If OFF is still inside its debounce
         * interval, suppress ON until that OFF candidate is either accepted or
         * rejected; this prevents a brief ON pulse during near-simultaneous presses. */
        bool off_pending_active = off_candidate_active && !off_stable_active;
        if (off_event || (off_stable_active && on_event)) {
            third_wire_request_output(false, "RF remote button 2 (OFF)");
        } else if (on_event && !off_pending_active) {
            third_wire_request_output(true, "RF remote button 1 (ON)");
        }
    }
}
