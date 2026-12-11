#include "nrf_pwm.h"
#include "nrfx_pwm.h"
#include "esl_pwm.h"

static nrfx_pwm_t pwm_0 = NRFX_PWM_INSTANCE(0);
static nrfx_pwm_config_t pwm_0_cfg = NRFX_PWM_DEFAULT_CONFIG;
static nrf_pwm_values_individual_t seq_values_0;
static nrf_pwm_sequence_t seq_0 =
{
    .values.p_individual = &seq_values_0,
    .length = NRF_PWM_VALUES_LENGTH(seq_values_0),
    .repeats = 0,
    .end_delay = 0
};

void led_pwm_init(void)
{          
    pwm_0_cfg.load_mode         = NRF_PWM_LOAD_INDIVIDUAL;
    pwm_0_cfg.output_pins[0]    = LED1_G | NRFX_PWM_PIN_INVERTED;
    pwm_0_cfg.output_pins[1]    = LED2_R | NRFX_PWM_PIN_INVERTED;
    pwm_0_cfg.output_pins[2]    = LED2_G | NRFX_PWM_PIN_INVERTED;
    pwm_0_cfg.output_pins[3]    = LED2_B | NRFX_PWM_PIN_INVERTED;

    nrfx_pwm_init(&pwm_0, &pwm_0_cfg, NULL);
    nrfx_pwm_simple_playback(&pwm_0, &seq_0, 1, NRFX_PWM_FLAG_LOOP);
}

void update_status_pwm(uint16_t status_duty)
{
    seq_values_0.channel_0 = status_duty;
}

void update_rgb_pwm(rgb_color_t rgb)
{    
    seq_values_0.channel_1 = (uint16_t)(((uint32_t)rgb.red * NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE + (MAX_RGB / 2)) / MAX_RGB);
    seq_values_0.channel_2 = (uint16_t)(((uint32_t)rgb.green * NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE + (MAX_RGB / 2)) / MAX_RGB);
    seq_values_0.channel_3 = (uint16_t)(((uint32_t)rgb.blue * NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE + (MAX_RGB / 2)) / MAX_RGB);
}
