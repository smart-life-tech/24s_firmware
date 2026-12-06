/**
 * pwm_mode.c — LEDC PWM helpers
 *
 * The INA240A1D has built-in enhanced PWM rejection rated to 100kHz.
 * Our 20kHz target is well within spec and does not require external blanking.
 * TLV3501 OCP threshold remains valid during PWM switching.
 */


#include "pwm_mode.h"
#include "config.h"
#include "third_wire.h"
#include "driver/ledc.h"
#include "driver/adc.h"         
#include "esp_adc_cal.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "PWM";

extern esp_adc_cal_characteristics_t g_adc_chars;

/**
 * Set duty cycle 0-100%.
 * Uses the ESP32-S3 LEDC 11-bit timer: max counts = 2047.
 */
void pwm_set_duty(uint32_t duty_pct)
{
    if (duty_pct > 100) duty_pct = 100;

    /* 11-bit maximum at 20 kHz: 2047 counts */
    uint32_t duty_counts = (duty_pct * LEDC_DUTY_MAX) / 100UL;

    ledc_set_duty(LEDC_SPEED_MODE, LEDC_CHANNEL, duty_counts);
    ledc_update_duty(LEDC_SPEED_MODE, LEDC_CHANNEL);

    ESP_LOGD(TAG, "PWM duty: %d%% (%d counts)", duty_pct, duty_counts);
}

void pwm_start(uint32_t duty_pct)
{
    pwm_set_duty(duty_pct);
    ESP_LOGI(TAG, "PWM started @ %d%% 20kHz", duty_pct);
}

void pwm_stop(void)
{
    ledc_stop(LEDC_SPEED_MODE, LEDC_CHANNEL, 0);
    ESP_LOGI(TAG, "PWM stopped");
}


uint32_t pot_read_position_pct(void)
{
    
    uint32_t accumulator = 0U;

    for (int i = 0; i < POT_OVERSAMPLE_N; i++) {
        int raw = adc1_get_raw(PIN_POT_ADC_CH);
        if (raw < 0) {
            
            ESP_LOGW(TAG, "pot_read_position_pct: adc1_get_raw error sample %d", i);
            raw = 0;
        }
        accumulator += (uint32_t)raw;
    }

    uint32_t adc_avg = accumulator >> 5;

    uint32_t position_pct;

    if (adc_avg <= POT_DEADBAND_LOW) {
        position_pct = 0U;
    } else if (adc_avg >= POT_DEADBAND_HIGH) {
        position_pct = 100U;
    } else {
        uint32_t span = POT_DEADBAND_HIGH - POT_DEADBAND_LOW;
        uint32_t numerator = (adc_avg - POT_DEADBAND_LOW) * 100UL;
        position_pct = numerator / span;
        if (position_pct > 100U) position_pct = 100U;
    }

    ESP_LOGD(TAG, "potentiometer: adc_avg=%u position=%u%%", adc_avg, position_pct);
    return position_pct;
}

