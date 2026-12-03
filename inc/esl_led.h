#ifndef ESL_LED_H
#define ESL_LED_H

#include <stdint.h>
#include "esl_types.h"
#include "nrf_gpio.h"
#include "app_timer.h"

#define ESL_LEDS_NUMBER     4

#define LED1_G  NRF_GPIO_PIN_MAP(0,6)
#define LED2_R  NRF_GPIO_PIN_MAP(0,8)
#define LED2_G  NRF_GPIO_PIN_MAP(1,9)
#define LED2_B  NRF_GPIO_PIN_MAP(0,12)

#define ESL_DEFAULT_HUE(a, b)   ((uint16_t)((MAX_HUE * ((a) * 10 + (b)) + 50) / 100))
#define ESL_DEFAULT_SATURATION  MAX_SAT
#define ESL_DEFAULT_VALUE       MAX_VAL

#define ESL_PWM_TICK            APP_TIMER_TICKS(20)
#define ESL_STATUS_STEP_SLOW    20
#define ESL_STATUS_STEP_FAST    50
#define ESL_HSV_STEP            1

#define SMOOTH_VALUE_CYCLE(value_ptr, phase_ptr, step, top_value) \
        smooth_value_cycle((value_ptr), (sizeof(*(value_ptr)) == sizeof(uint16_t)), (phase_ptr), (step), (top_value))

typedef enum
{
    VIEWING = 0,
    EDITING_H = 1,
    EDITING_S = 2,
    EDITING_V = 3,
    LED_STATE_COUNT = 4
} led_state_t;

typedef enum
{
    VIEW_COLOUR_ALL = 0,
    CHANGE_MODE,
    START_EDITING,
    STOP_EDITING,
    PWM_TICK,
    LED_EVENT_COUNT
} led_event_t;

typedef struct
{
    bool status;
    bool hue;
    bool sat;
    bool val;
} led_phase_t;

typedef void (*led_save_colour_callback_t)(hsv_colour_t new_colour);

typedef struct
{
    led_save_colour_callback_t save_colour_callback;
    led_state_t state;
    hsv_colour_t current_colour;
    hsv_colour_t new_colour;
    rgb_colour_t rgb_colour;
    led_phase_t phase;
    uint16_t status_duty;
    volatile led_event_t btn_event;
    volatile bool tick_event;
    bool is_editing;
} led_colour_context_t;

void esl_led_pwm_process(void);

void esl_pwm_led_config(hsv_colour_t start_colour, led_save_colour_callback_t save_colour);

void view_current_colour(void);

void change_mode(void);

void start_editing(void);

void stop_editing(void);

rgb_colour_t hsv_to_rgb(hsv_colour_t* hsv);

#if ESTC_USB_CLI_ENABLED
hsv_colour_t rgb_to_hsv(rgb_colour_t* rgb);

hsv_colour_t current_hsv_from_cli_request(void);

rgb_colour_t current_rgb_from_cli_request(void);

void rgb_from_cli_set(rgb_colour_t* colour);

void hsv_from_cli_set(hsv_colour_t* colour);

#endif

#endif