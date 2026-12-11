#ifndef ESL_LED_CTRL_H
#define ESL_LED_CTRL_H

#include "app_timer.h"
#include "esl_types.h"

#define ESL_PWM_TICK    APP_TIMER_TICKS(20)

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
    VIEW_COLOR_ALL = 0,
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

typedef struct
{
    save_color_callback_t save_color_callback;
    uint32_t log_counter;
    hsv_color_t current_color;
    hsv_color_t new_color;
    led_phase_t phase;
    uint16_t status_duty;
    rgb_color_t rgb_color;
    led_state_t state;
    volatile led_event_t btn_event;
    volatile bool tick_event;
    bool is_editing;
} led_color_context_t;

void esl_led_pwm_process(void);

void esl_led_init(hsv_color_t start_color, save_color_callback_t save_color);

void view_current_color(void);

void change_mode(void);

void start_editing(void);

void stop_editing(void);

rgb_color_t hsv_to_rgb(hsv_color_t* hsv);

#if ESTC_USB_CLI_ENABLED
hsv_color_t current_hsv_request(void);

rgb_color_t current_rgb_request(void);

void rgb_set(rgb_color_t* color);

void hsv_set(hsv_color_t* color);

#endif

#endif
