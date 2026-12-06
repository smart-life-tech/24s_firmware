/**
 * third_wire.c — Shared output arbitration, Third-Wire trigger and physical mode selector.
 *
 * Control sources only request ON/OFF. GPIO14 alone selects the operating level:
 * LOW = 50% PWM at 20 kHz; HIGH = 100% continuous gate drive.
 */
#include "third_wire.h"
#include "pwm_mode.h"
#include "config.h"
#include "hardware_init.h"
#include "black_box.h"
#include "mqtt_telemetry.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <string.h>

static const char *TAG = "OUTPUT_CTRL";

static op_mode_t selected_mode_locked(void)
{
    return g_sys.power_selector_50pct ? MODE_PWM : MODE_FULL_POWER;
}

static uint32_t selected_duty_locked(void)
{
    return g_sys.power_selector_50pct ? 50U : 100U;
}

static bool output_inhibited_locked(bool recovery_authorized)
{
    uint32_t faults = g_sys.protection_fault_mask;
    bool recovery_state = g_sys.scp_state == SCP_STATE_RETRY_PROBE ||
                          g_sys.scp_state == SCP_STATE_GATE_RESTORE;
    return !g_sys.output_enable_requested ||
           !g_sys.third_wire_valid ||
           !g_sys.power_selector_valid ||
           g_sys.permanent_fault ||
           (!recovery_authorized && g_sys.fault_active) ||
           (recovery_authorized &&
            (!recovery_state || (faults & PROT_FAULT_SCP) == 0U ||
             (faults & ~PROT_FAULT_SCP) != 0U));
}

static void force_output_off_locked(void)
{
    ledc_stop(LEDC_SPEED_MODE, LEDC_CHANNEL, 0);
    gpio_set_level(PIN_GATE_CTRL, 0);
    g_sys.gate_state = GATE_OFF;
}

static void drive_output_locked(op_mode_t mode, uint32_t duty_pct)
{
    switch (mode) {
    case MODE_OFF:
        ledc_stop(LEDC_SPEED_MODE, LEDC_CHANNEL, 0);
        gpio_set_level(PIN_GATE_CTRL, 0);
        break;
    case MODE_FULL_POWER:
        ledc_stop(LEDC_SPEED_MODE, LEDC_CHANNEL, 0);
        gpio_set_level(PIN_GATE_CTRL, 1);
        break;
    case MODE_PWM:
        pwm_set_duty(duty_pct);
        break;
    }

    g_sys.gate_state = (mode == MODE_OFF || (mode == MODE_PWM && duty_pct == 0U)) ? GATE_OFF :
                       (mode == MODE_FULL_POWER) ? GATE_FULL_POWER : GATE_PWM;
}

void third_wire_refresh_output(void)
{
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    if (output_inhibited_locked(false)) {
        g_sys.op_mode = MODE_OFF;
        g_sys.pwm_duty_pct = 0U;
        force_output_off_locked();
        xSemaphoreGive(g_state_mutex);
        return;
    }

    op_mode_t mode = selected_mode_locked();
    uint32_t duty = selected_duty_locked();
    g_sys.op_mode = mode;
    g_sys.pwm_duty_pct = duty;
    drive_output_locked(mode, duty);
    xSemaphoreGive(g_state_mutex);
}

void third_wire_request_output(bool enabled, const char *source)
{
    op_mode_t requested_mode = MODE_OFF;
    bool accepted = true;

    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    if (enabled && (!g_sys.third_wire_valid || !g_sys.power_selector_valid ||
                    g_sys.fault_active || g_sys.protection_fault_mask != 0U ||
                    g_sys.permanent_fault)) {
        g_sys.output_enable_requested = false;
        accepted = false;
    } else {
        g_sys.output_enable_requested = enabled;
        if (enabled) requested_mode = selected_mode_locked();
    }
    xSemaphoreGive(g_state_mutex);

    third_wire_refresh_output();

    if (!accepted) {
        ESP_LOGW(TAG, "%s ON request rejected: control input not ready or protection active",
                 source ? source : "Control source");
        mqtt_publish_gate_state_change(MODE_OFF);
        return;
    }

    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    requested_mode = g_sys.op_mode;
    xSemaphoreGive(g_state_mutex);

    ESP_LOGI(TAG, "%s request: %s; selected mode=%s (%u%%)",
             source ? source : "Control source", enabled ? "ON" : "OFF",
             requested_mode == MODE_PWM ? "50% PWM" :
             requested_mode == MODE_FULL_POWER ? "100%" : "OFF",
             enabled ? (requested_mode == MODE_PWM ? 50U : 100U) : 0U);
    black_box_write_gate_change(requested_mode);
    mqtt_publish_gate_state_change(requested_mode);
}

void third_wire_task(void *arg)
{
    (void)arg;
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    g_sys.output_enable_requested = false;
    g_sys.third_wire_high = false;
    g_sys.third_wire_valid = false;
    g_sys.power_selector_50pct = true; /* Safe default until selector is sampled. */
    g_sys.power_selector_valid = false;
    g_sys.op_mode = MODE_OFF;
    g_sys.pwm_duty_pct = 0U;
    force_output_off_locked();
    xSemaphoreGive(g_state_mutex);

    ESP_LOGI(TAG, "Output control starting; output forced OFF until inputs are stable");

    bool tw_candidate_valid = false;
    bool tw_candidate = false;
    bool tw_stable = false;
    int64_t tw_candidate_since = 0;
    bool tw_initialized = false;
    bool tw_valid = false;

    bool sel_candidate_valid = false;
    bool sel_candidate = false;
    bool sel_stable = false;
    int64_t sel_candidate_since = 0;
    bool sel_initialized = false;
    bool sel_valid = false;

    bool tw_error_logged = false;
    bool sel_error_logged = false;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(CONTROL_INPUT_POLL_MS));
        int64_t now_us = esp_timer_get_time();
        int tw_level = gpio_get_level(PIN_THIRD_WIRE);
        int sel_level = gpio_get_level(PIN_POWER_SELECTOR);

        /* Third-Wire is a debounced ON/OFF input: HIGH requests ON, LOW requests OFF.
         * Its boot-time level is only baselined; it never auto-starts the output. */
        if (tw_level < 0) {
            xSemaphoreTake(g_state_mutex, portMAX_DELAY);
            g_sys.third_wire_valid = false;
            g_sys.output_enable_requested = false;
            g_sys.op_mode = MODE_OFF;
            g_sys.pwm_duty_pct = 0U;
            force_output_off_locked();
            xSemaphoreGive(g_state_mutex);
            tw_candidate_valid = false;
            tw_initialized = false;
            tw_valid = false;
            if (!tw_error_logged) {
                ESP_LOGE(TAG, "Third-Wire read failed; output disabled");
                tw_error_logged = true;
            }
        } else {
            tw_error_logged = false;
            bool raw_tw = (tw_level != 0);
            if (!tw_candidate_valid || raw_tw != tw_candidate) {
                tw_candidate_valid = true;
                tw_candidate = raw_tw;
                tw_candidate_since = now_us;
                if (tw_initialized) {
                    tw_valid = false;
                    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
                    g_sys.third_wire_valid = false;
                    g_sys.op_mode = MODE_OFF;
                    g_sys.pwm_duty_pct = 0U;
                    force_output_off_locked();
                    xSemaphoreGive(g_state_mutex);
                }
            } else if ((!tw_initialized || !tw_valid ||
                        tw_candidate != tw_stable) &&
                       (now_us - tw_candidate_since) >=
                       ((int64_t)THIRD_WIRE_DEBOUNCE_MS * 1000LL)) {
                if (!tw_initialized) {
                    tw_stable = tw_candidate;
                    tw_initialized = true;
                    tw_valid = true;
                    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
                    g_sys.third_wire_high = tw_stable;
                    g_sys.third_wire_valid = true;
                    xSemaphoreGive(g_state_mutex);
                    ESP_LOGI(TAG, "Third-Wire input baselined at %s; no boot-time activation",
                             tw_stable ? "HIGH" : "LOW");
                    third_wire_refresh_output();
                } else {
                    bool changed = (tw_stable != tw_candidate);
                    tw_stable = tw_candidate;
                    tw_valid = true;
                    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
                    g_sys.third_wire_high = tw_stable;
                    g_sys.third_wire_valid = true;
                    xSemaphoreGive(g_state_mutex);
                    if (changed) {
                        third_wire_request_output(tw_stable, "Third-Wire");
                    } else {
                        third_wire_refresh_output(); /* Recovered from a short bounce. */
                    }
                }
            }
        }

        /* GPIO14: LOW = 50% PWM; HIGH = 100% continuous. The selector affects
         * only the operating level, never the ON/OFF request state. */
        if (sel_level < 0) {
            xSemaphoreTake(g_state_mutex, portMAX_DELAY);
            g_sys.power_selector_valid = false;
            g_sys.output_enable_requested = false;
            g_sys.op_mode = MODE_OFF;
            g_sys.pwm_duty_pct = 0U;
            force_output_off_locked();
            xSemaphoreGive(g_state_mutex);
            sel_candidate_valid = false;
            sel_initialized = false;
            sel_valid = false;
            if (!sel_error_logged) {
                ESP_LOGE(TAG, "Power selector read failed; output disabled");
                sel_error_logged = true;
            }
        } else {
            sel_error_logged = false;
            bool raw_sel = (sel_level != 0);
            if (!sel_candidate_valid || raw_sel != sel_candidate) {
                sel_candidate_valid = true;
                sel_candidate = raw_sel;
                sel_candidate_since = now_us;
                if (sel_initialized) {
                    sel_valid = false;
                    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
                    g_sys.power_selector_valid = false;
                    g_sys.op_mode = MODE_OFF;
                    g_sys.pwm_duty_pct = 0U;
                    force_output_off_locked();
                    xSemaphoreGive(g_state_mutex);
                }
            } else if ((!sel_initialized || !sel_valid ||
                        sel_candidate != sel_stable) &&
                       (now_us - sel_candidate_since) >=
                       ((int64_t)POWER_SELECTOR_DEBOUNCE_MS * 1000LL)) {
                bool changed = sel_initialized && (sel_stable != sel_candidate);
                sel_stable = sel_candidate;
                sel_initialized = true;
                sel_valid = true;
                xSemaphoreTake(g_state_mutex, portMAX_DELAY);
                g_sys.power_selector_50pct = !sel_stable;
                g_sys.power_selector_valid = true;
                xSemaphoreGive(g_state_mutex);
                if (changed) {
                    ESP_LOGI(TAG, "Power mode changed to %s",
                             sel_stable ? "100%" : "50% PWM");
                    third_wire_refresh_output();
                    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
                    op_mode_t mode = g_sys.op_mode;
                    xSemaphoreGive(g_state_mutex);
                    black_box_write_gate_change(mode);
                    mqtt_publish_gate_state_change(mode);
                } else {
                    third_wire_refresh_output(); /* Initial baseline or restored after bounce. */
                }
            }
        }
    }
}

bool third_wire_apply_recovery_probe(uint32_t duty_pct)
{
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    if (!g_sys.third_wire_valid || !g_sys.power_selector_valid ||
        output_inhibited_locked(true)) {
        force_output_off_locked();
        xSemaphoreGive(g_state_mutex);
        return false;
    }
    drive_output_locked(MODE_PWM, duty_pct);
    xSemaphoreGive(g_state_mutex);
    return true;
}

void third_wire_apply_recovery_mode(void)
{
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    if (!g_sys.third_wire_valid || !g_sys.power_selector_valid ||
        output_inhibited_locked(true)) {
        force_output_off_locked();
        xSemaphoreGive(g_state_mutex);
        return;
    }
    op_mode_t mode = selected_mode_locked();
    uint32_t duty = selected_duty_locked();
    g_sys.op_mode = mode;
    g_sys.pwm_duty_pct = duty;
    drive_output_locked(mode, duty);
    xSemaphoreGive(g_state_mutex);
}

void third_wire_set_mode_from_mqtt(const char *action)
{
    if (!action) return;
    if (strcmp(action, "ON") == 0 || strcmp(action, "PWM") == 0) {
        third_wire_request_output(true, "MQTT/app");
    } else if (strcmp(action, "OFF") == 0) {
        third_wire_request_output(false, "MQTT/app");
    } else {
        ESP_LOGW(TAG, "Rejected unsupported gate action");
    }
}

void third_wire_set_pwm_duty(uint32_t duty_pct)
{
    if (duty_pct > 100U) {
        ESP_LOGW(TAG, "Rejected invalid PWM duty %u%%", (unsigned)duty_pct);
        return;
    }
    /* Backward-compatible MQTT topic: its nonzero value is an ON request only.
     * The physical selector, not the MQTT payload, chooses 50% or 100%. */
    third_wire_request_output(duty_pct != 0U, "MQTT/app PWM topic");
}
