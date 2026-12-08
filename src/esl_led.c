
#include "nrf_pwm.h"
#include "nrfx_pwm.h"
#include "esl_led.h"
#include "esl_log.h"

static void esl_fsm_led(led_event_t event);
static void pwm_ticks_handler(void);
static void change_mode_handler(led_state_t new_state);

static bool is_color_diff(hsv_color_t current, hsv_color_t new);
static void update_status_pwm(uint16_t status_duty);
static void update_rgb_pwm(void);
static void smooth_value_cycle(void* value_ptr,
                               bool is_uint16,
                               bool* phase_down,
                               uint16_t step,
                               uint16_t top_value);

static void pwm_0_tick_handler(void* p_context);

#if ESTC_USB_CLI_ENABLED
static uint8_t max_value_3(uint8_t a, uint8_t b, uint8_t c);
static uint8_t min_value_3(uint8_t a, uint8_t b, uint8_t c);
#endif

static nrfx_pwm_t pwm_0            = NRFX_PWM_INSTANCE(0);
static nrfx_pwm_config_t pwm_0_cfg = NRFX_PWM_DEFAULT_CONFIG;
static nrf_pwm_values_individual_t pwm_0_seq_values;
static nrf_pwm_sequence_t seq_0 =
{
    .values.p_individual = &pwm_0_seq_values,
    .length = NRF_PWM_VALUES_LENGTH(pwm_0_seq_values),
    .repeats = 0,
    .end_delay = 0
};

APP_TIMER_DEF(pwm_0_tick);

static char* led_state_names[LED_STATE_COUNT] = 
{
    [VIEWING]   = "VIEWING",
    [EDITING_H] = "EDITING_H",
    [EDITING_S] = "EDITING_S",
    [EDITING_V] = "EDITING_V"
};

static char* led_event_names[LED_EVENT_COUNT] =
{
    [VIEW_COLOR_ALL] = "Current color: ",
    [CHANGE_MODE]    = "Change mode!",
    [START_EDITING]  = "Editing!",
    [STOP_EDITING]   = "Stop editing!",
    [PWM_TICK]       = "PWM tick"
};

static led_color_context_t led_color_context =
{
    .save_color_callback = NULL,
    .state = VIEWING,
    .phase.status = false,
    .phase.hue = false,
    .phase.sat = false,
    .phase.val = false,
    .status_duty = MIN_COLOR_VALUE,
    .btn_event = LED_EVENT_COUNT,
    .tick_event = false,
    .is_editing = false,
};

static void esl_fsm_led(led_event_t event)
{
    if (event == PWM_TICK)
    {
        pwm_ticks_handler();
        goto esl_fsm_led_end;
    }

    if (event == VIEW_COLOR_ALL)
    {
        led_color_context.rgb_color = hsv_to_rgb(&led_color_context.new_color);
        esl_log_color_hsv(led_event_names[event], &led_color_context.new_color);
        esl_log_color_rgb(led_event_names[event], &led_color_context.rgb_color);
    }

    if (event == CHANGE_MODE)
    {
        led_state_t new_state = (led_color_context.state + 1) % LED_STATE_COUNT;
        ESL_LOG_INFO("%s State: %s -> %s",
                     led_event_names[event],
                     led_state_names[led_color_context.state],
                     led_state_names[new_state]);
        __SEV();
        change_mode_handler(new_state);
        goto esl_fsm_led_end;
    }

    if (led_color_context.state != VIEWING)
    {
        if (event == START_EDITING)
        {
            led_color_context.is_editing = true;
        }
        else if (event == STOP_EDITING && led_color_context.is_editing)
        {
            led_color_context.is_editing = false;
        }   
    }     
    
esl_fsm_led_end:
    return;
}

static void pwm_ticks_handler(void) 
{
    static uint32_t log_counter = 0;
    
    if (led_color_context.state == EDITING_H) {
        SMOOTH_VALUE_CYCLE(&led_color_context.status_duty,
                           &led_color_context.phase.status,
                           ESL_STATUS_STEP_SLOW,
                           NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE);
        update_status_pwm(led_color_context.status_duty);
    } 
    else if (led_color_context.state == EDITING_S) {
        SMOOTH_VALUE_CYCLE(&led_color_context.status_duty,
                           &led_color_context.phase.status,
                           ESL_STATUS_STEP_FAST,
                           NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE);
        update_status_pwm(led_color_context.status_duty);
    }

    if (!led_color_context.is_editing)
    {
        goto pwm_ticks_handler_end;
    }

    switch (led_color_context.state)
    {
        case EDITING_H:
        {
            SMOOTH_VALUE_CYCLE(&led_color_context.new_color.hue, &led_color_context.phase.hue, ESL_HSV_STEP, MAX_HUE);
            break;
        }
        case EDITING_S:
        {
            SMOOTH_VALUE_CYCLE(&led_color_context.new_color.sat, &led_color_context.phase.sat, ESL_HSV_STEP, MAX_SAT);
            break;
        }
        case EDITING_V:
        {
            SMOOTH_VALUE_CYCLE(&led_color_context.new_color.val, &led_color_context.phase.val, ESL_HSV_STEP, MAX_VAL);
            break;
        }
        default:
            break;
    }

    update_rgb_pwm();

    log_counter++;
    if (log_counter == LOG_TICK)
    {
        esl_log_color_hsv(led_event_names[START_EDITING], &led_color_context.new_color);
        log_counter = 0;
    }

pwm_ticks_handler_end:
    return;
}

static void change_mode_handler(led_state_t new_state)
{
    led_state_t last_state = led_color_context.state;
    led_color_context.state = new_state;
    led_color_context.is_editing = false;

    if (last_state == VIEWING)
    {
        app_timer_start(pwm_0_tick, ESL_PWM_TICK, NULL);
    }
    else if (new_state == VIEWING)
    {
        app_timer_stop(pwm_0_tick);
    }

    switch (led_color_context.state)
    {
        case VIEWING:
        {
        if (is_color_diff(led_color_context.current_color, led_color_context.new_color))
        {
            led_color_context.current_color = led_color_context.new_color;

            if (led_color_context.save_color_callback != NULL)
            {
                led_color_context.save_color_callback(&led_color_context.new_color, true);
            }

            esl_log_info("New color saved!");
        }            
            update_status_pwm(MIN_COLOR_VALUE);
            break;
        }
        case EDITING_V:
        {
            update_status_pwm(NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE);
            break;
        }   
        default:
        {
            break;
        }
    }
}

static bool is_color_diff(hsv_color_t current, hsv_color_t new)
{
    return (current.hue != new.hue) || (current.sat != new.sat) || (current.val != new.val);
}

static void update_status_pwm(uint16_t status_duty)
{
    pwm_0_seq_values.channel_0 = status_duty;
}

static void update_rgb_pwm(void)
{    
    led_color_context.rgb_color = hsv_to_rgb(&led_color_context.new_color);   

    pwm_0_seq_values.channel_1 = (uint16_t)((led_color_context.rgb_color.red * NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE + 127) / 255);
    pwm_0_seq_values.channel_2 = (uint16_t)((led_color_context.rgb_color.green * NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE + 127) / 255);
    pwm_0_seq_values.channel_3 = (uint16_t)((led_color_context.rgb_color.blue * NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE + 127) / 255);
}

static void smooth_value_cycle(void* value_ptr,
                               bool is_uint16,
                               bool* phase_down,
                               uint16_t step,
                               uint16_t top_value)
{   
    if (value_ptr == NULL || phase_down == NULL)
    {
        esl_log_error("NULL pointer!");
        goto smooth_value_cycle_end;
    }
    
    uint32_t value = is_uint16 ? *(uint16_t*)value_ptr : *(uint8_t*)value_ptr;
    
    if (*phase_down)
    {
        *phase_down = (value > step);
        value = *phase_down ? (value - step) : MIN_COLOR_VALUE;
    }
    else
    {
        *phase_down = (value + step >= top_value);
        value = *phase_down ? top_value : (value + step);
    }

    if (is_uint16)
    {
        *(uint16_t*)value_ptr = (uint16_t)value;
    }
    else
    {
        *(uint8_t*)value_ptr = (uint8_t)value;
    }

smooth_value_cycle_end:
    return;
}

static void pwm_0_tick_handler(void * p_context)
{
    led_color_context.tick_event = true;
}

void esl_pwm_led_config(hsv_color_t start_color, save_color_callback_t save_color)
{          
    pwm_0_cfg.load_mode = NRF_PWM_LOAD_INDIVIDUAL;
    pwm_0_cfg.output_pins[0] = LED1_G | NRFX_PWM_PIN_INVERTED;
    pwm_0_cfg.output_pins[1] = LED2_R | NRFX_PWM_PIN_INVERTED;
    pwm_0_cfg.output_pins[2] = LED2_G | NRFX_PWM_PIN_INVERTED;
    pwm_0_cfg.output_pins[3] = LED2_B | NRFX_PWM_PIN_INVERTED;

    app_timer_create(&pwm_0_tick, APP_TIMER_MODE_REPEATED, pwm_0_tick_handler);

    nrfx_pwm_init(&pwm_0, &pwm_0_cfg, NULL);

    led_color_context.save_color_callback = save_color;
    led_color_context.current_color = start_color;
    led_color_context.new_color = start_color;

    update_rgb_pwm();
    
    nrfx_pwm_simple_playback(&pwm_0, &seq_0, 1, NRFX_PWM_FLAG_LOOP);
}

void esl_led_pwm_process(void)
{
    if (led_color_context.btn_event != LED_EVENT_COUNT)
    {
        led_event_t event = led_color_context.btn_event;
        led_color_context.btn_event = LED_EVENT_COUNT;
        esl_fsm_led(event);
    }    
    
    if (led_color_context.tick_event)
    {
        led_color_context.tick_event = false;
        esl_fsm_led(PWM_TICK);
    }
}

void view_current_color(void)
{
    led_color_context.btn_event = VIEW_COLOR_ALL;
}

void change_mode(void)
{
   led_color_context.btn_event = CHANGE_MODE;
}

void start_editing(void)
{
    led_color_context.btn_event = START_EDITING;
}

void stop_editing(void)
{
    led_color_context.btn_event = STOP_EDITING;
}

rgb_color_t hsv_to_rgb(hsv_color_t* hsv)
{    
    rgb_color_t out_color;
    uint32_t s, v;
    
    if (hsv->sat == MIN_COLOR_VALUE) 
    {
        out_color.red = out_color.green = out_color.blue = (uint8_t)(((uint32_t)hsv->val * MAX_RGB + 50) / 100);
        goto hsv_to_rgb_end;
    }

    uint16_t h = hsv->hue % 360;
    uint8_t region = h / 60;
    uint16_t remainder = (h % 60) * MAX_RGB / 60;

    s = ((uint32_t)hsv->sat * MAX_RGB + 50) / 100;
    v = ((uint32_t)hsv->val * MAX_RGB + 50) / 100;

    uint8_t p = (uint8_t)((v * (MAX_RGB - s) + MAX_RGB / 2) / MAX_RGB);
    uint8_t q = (uint8_t)((v * (MAX_RGB - ((s * remainder + MAX_RGB / 2) / MAX_RGB)) + MAX_RGB / 2) / MAX_RGB);
    uint8_t t = (uint8_t)((v * (MAX_RGB - ((s * (MAX_RGB - remainder) + MAX_RGB / 2) / MAX_RGB)) + MAX_RGB / 2) / MAX_RGB);

    switch (region)
    {
        case 0:  
            out_color.red = v; out_color.green = t; out_color.blue = p;
            break;
        case 1:
            out_color.red = q; out_color.green = v; out_color.blue = p;
            break;
        case 2:
            out_color.red = p; out_color.green = v; out_color.blue = t;
            break;
        case 3:
            out_color.red = p; out_color.green = q; out_color.blue = v;
            break;
        case 4:
            out_color.red = t; out_color.green = p; out_color.blue = v;
            break;
        default:
            out_color.red = v; out_color.green = p; out_color.blue = q;
            break;
    }

hsv_to_rgb_end:
    return out_color;
}

#if ESTC_USB_CLI_ENABLED
static uint8_t max_value_3(uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t res = (a > b) ? a : b;
    return (res > c) ? res : c;
}

static uint8_t min_value_3(uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t res = (a < b) ? a : b;
    return (res < c) ? res : c;
}

hsv_color_t rgb_to_hsv(rgb_color_t* rgb)
{
    hsv_color_t out_color;
    int32_t hue = MIN_COLOR_VALUE;
    int32_t max_val = (int32_t)(max_value_3(rgb->red, rgb->green, rgb->blue));
    int32_t min_val = (int32_t)(min_value_3(rgb->red, rgb->green, rgb->blue));
    int32_t delta = max_val - min_val;

    out_color.val = (uint8_t)((max_val * 100 + MAX_RGB / 2) / MAX_RGB);

    if (max_val == MIN_COLOR_VALUE || delta == MIN_COLOR_VALUE)
    {
        out_color.sat = MIN_COLOR_VALUE;
        out_color.hue = MIN_COLOR_VALUE;
        goto rgb_to_hsv_end;
    }

   out_color.sat = (uint8_t)((delta * 100 + max_val / 2) / max_val);

    if (max_val == rgb->red)
    {
        hue = (60 * (rgb->green - rgb->blue)) / delta;
        if (hue < MIN_COLOR_VALUE)
        {
            hue += 360;
        }
    }
    else if (max_val == rgb->green)
    {
        hue = 120 + (60 * (rgb->blue - rgb->red)) / delta;
    }
    else
    {
        hue = 240 + (60 * (rgb->red - rgb->green)) / delta;
    }

    out_color.hue = (uint16_t)hue;

rgb_to_hsv_end:
    return out_color;
}

hsv_color_t current_hsv_request(void)
{
    return led_color_context.new_color;
}

rgb_color_t current_rgb_request(void)
{
    return led_color_context.rgb_color;
}

void rgb_set(rgb_color_t* color)
{
    led_color_context.rgb_color = *color;
    led_color_context.new_color = rgb_to_hsv(color);
    update_rgb_pwm();

    if (led_color_context.save_color_callback != NULL)
    {
        led_color_context.save_color_callback(&led_color_context.new_color, true);
    }
}

void hsv_set(hsv_color_t* color)
{
    led_color_context.new_color = *color;
    update_rgb_pwm();

    if (led_color_context.save_color_callback != NULL)
    {
        led_color_context.save_color_callback(&led_color_context.new_color, true);
    }
}
#endif