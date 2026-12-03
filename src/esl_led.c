
#include "nrf_pwm.h"
#include "nrfx_pwm.h"
#include "esl_led.h"
#include "esl_log.h"

static void esl_fsm_led(led_event_t event);
static void pwm_ticks_handler(void);
static void change_mode_handler(led_state_t new_state);

static bool is_colour_diff(hsv_colour_t current, hsv_colour_t new);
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
    [VIEW_COLOUR_ALL] = "Current colour: ",
    [CHANGE_MODE]    = "Change mode!",
    [START_EDITING]  = "Editing!",
    [STOP_EDITING]   = "Stop editing!",
    [PWM_TICK]       = "PWM tick"
};

static led_colour_context_t led_colour_context =
{
    .save_colour_callback = NULL,
    .state = VIEWING,
    .phase.status = false,
    .phase.hue = false,
    .phase.sat = false,
    .phase.val = false,
    .status_duty = MIN_COLOUR_VALUE,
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

    if (event == VIEW_COLOUR_ALL)
    {
        led_colour_context.rgb_colour = hsv_to_rgb(&led_colour_context.new_colour);
        esl_log_colour_hsv(led_event_names[event], &led_colour_context.new_colour);
        esl_log_colour_rgb(led_event_names[event], &led_colour_context.rgb_colour);
    }

    if (event == CHANGE_MODE)
    {
        led_state_t new_state = (led_colour_context.state + 1) % LED_STATE_COUNT;
        ESL_LOG_INFO("%s State: %s -> %s",
                     led_event_names[event],
                     led_state_names[led_colour_context.state],
                     led_state_names[new_state]);
        change_mode_handler(new_state);
        goto esl_fsm_led_end;
    }

    if (led_colour_context.state != VIEWING)
    {
        if (event == START_EDITING)
        {
            led_colour_context.is_editing = true;
        }
        else if (event == STOP_EDITING && led_colour_context.is_editing)
        {
            led_colour_context.is_editing = false;
        }   
    }     
    
esl_fsm_led_end:
    return;
}

static void pwm_ticks_handler(void) 
{
    static uint32_t log_counter = 0;
    
    if (led_colour_context.state == EDITING_H) {
        SMOOTH_VALUE_CYCLE(&led_colour_context.status_duty,
                           &led_colour_context.phase.status,
                           ESL_STATUS_STEP_SLOW,
                           NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE);
        update_status_pwm(led_colour_context.status_duty);
    } 
    else if (led_colour_context.state == EDITING_S) {
        SMOOTH_VALUE_CYCLE(&led_colour_context.status_duty,
                           &led_colour_context.phase.status,
                           ESL_STATUS_STEP_FAST,
                           NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE);
        update_status_pwm(led_colour_context.status_duty);
    }

    if (!led_colour_context.is_editing)
    {
        goto pwm_ticks_handler_end;
    }

    switch (led_colour_context.state)
    {
        case EDITING_H:
        {
            SMOOTH_VALUE_CYCLE(&led_colour_context.new_colour.hue, &led_colour_context.phase.hue, ESL_HSV_STEP, MAX_HUE);
            break;
        }
        case EDITING_S:
        {
            SMOOTH_VALUE_CYCLE(&led_colour_context.new_colour.sat, &led_colour_context.phase.sat, ESL_HSV_STEP, MAX_SAT);
            break;
        }
        case EDITING_V:
        {
            SMOOTH_VALUE_CYCLE(&led_colour_context.new_colour.val, &led_colour_context.phase.val, ESL_HSV_STEP, MAX_VAL);
            break;
        }
        default:
            break;
    }

    update_rgb_pwm();

    log_counter++;
    if (log_counter == LOG_TICK)
    {
        esl_log_colour_hsv(led_event_names[START_EDITING], &led_colour_context.new_colour);
        log_counter = 0;
    }

pwm_ticks_handler_end:
    return;
}

static void change_mode_handler(led_state_t new_state)
{
    led_state_t last_state = led_colour_context.state;
    led_colour_context.state = new_state;
    led_colour_context.is_editing = false;

    if (last_state == VIEWING)
    {
        app_timer_start(pwm_0_tick, ESL_PWM_TICK, NULL);
    }
    else if (new_state == VIEWING)
    {
        app_timer_stop(pwm_0_tick);
    }

    switch (led_colour_context.state)
    {
        case VIEWING:
        {
        if (is_colour_diff(led_colour_context.current_colour, led_colour_context.new_colour))
        {
            led_colour_context.current_colour = led_colour_context.new_colour;

            if (led_colour_context.save_colour_callback != NULL)
            {
                led_colour_context.save_colour_callback(led_colour_context.new_colour);
            }

            ESL_LOG_INFO("New colour saved!");
        }            
            update_status_pwm(MIN_COLOUR_VALUE);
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

static bool is_colour_diff(hsv_colour_t current, hsv_colour_t new)
{
    return (current.hue != new.hue) || (current.sat != new.sat) || (current.val != new.val);
}

static void update_status_pwm(uint16_t status_duty)
{
    pwm_0_seq_values.channel_0 = status_duty;
}

static void update_rgb_pwm(void)
{    
    led_colour_context.rgb_colour = hsv_to_rgb(&led_colour_context.new_colour);   

    pwm_0_seq_values.channel_1 = (uint16_t)((led_colour_context.rgb_colour.red * NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE) / 255);
    pwm_0_seq_values.channel_2 = (uint16_t)((led_colour_context.rgb_colour.green * NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE) / 255);
    pwm_0_seq_values.channel_3 = (uint16_t)((led_colour_context.rgb_colour.blue * NRFX_PWM_DEFAULT_CONFIG_TOP_VALUE) / 255);
}

static void smooth_value_cycle(void* value_ptr,
                               bool is_uint16,
                               bool* phase_down,
                               uint16_t step,
                               uint16_t top_value)
{   
    if (value_ptr == NULL || phase_down == NULL)
    {
        ESL_LOG_DEBUG("NULL pointer!");
        goto smooth_value_cycle_end;
    }
    
    uint32_t value = is_uint16 ? *(uint16_t*)value_ptr : *(uint8_t*)value_ptr;
    
    if (*phase_down)
    {
        *phase_down = (value > step);
        value = *phase_down ? (value - step) : MIN_COLOUR_VALUE;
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
    led_colour_context.tick_event = true;
}

void esl_pwm_led_config(hsv_colour_t start_colour, led_save_colour_callback_t save_colour)
{          
    pwm_0_cfg.load_mode = NRF_PWM_LOAD_INDIVIDUAL;
    pwm_0_cfg.output_pins[0] = LED1_G | NRFX_PWM_PIN_INVERTED;
    pwm_0_cfg.output_pins[1] = LED2_R | NRFX_PWM_PIN_INVERTED;
    pwm_0_cfg.output_pins[2] = LED2_G | NRFX_PWM_PIN_INVERTED;
    pwm_0_cfg.output_pins[3] = LED2_B | NRFX_PWM_PIN_INVERTED;

    app_timer_create(&pwm_0_tick, APP_TIMER_MODE_REPEATED, pwm_0_tick_handler);

    nrfx_pwm_init(&pwm_0, &pwm_0_cfg, NULL);

    led_colour_context.save_colour_callback = save_colour;
    led_colour_context.current_colour = start_colour;
    led_colour_context.new_colour = start_colour;

    update_rgb_pwm();
    
    nrfx_pwm_simple_playback(&pwm_0, &seq_0, 1, NRFX_PWM_FLAG_LOOP);
}

void esl_led_pwm_process(void)
{
    if (led_colour_context.btn_event != LED_EVENT_COUNT)
    {
        led_event_t event = led_colour_context.btn_event;
        led_colour_context.btn_event = LED_EVENT_COUNT;
        esl_fsm_led(event);
    }    
    
    if (led_colour_context.tick_event)
    {
        led_colour_context.tick_event = false;
        esl_fsm_led(PWM_TICK);
    }
}

void view_current_colour(void)
{
    led_colour_context.btn_event = VIEW_COLOUR_ALL;
}

void change_mode(void)
{
   led_colour_context.btn_event = CHANGE_MODE;
}

void start_editing(void)
{
    led_colour_context.btn_event = START_EDITING;
}

void stop_editing(void)
{
    led_colour_context.btn_event = STOP_EDITING;
}

rgb_colour_t hsv_to_rgb(hsv_colour_t* hsv)
{    
    rgb_colour_t out_colour;
    uint32_t s, v;
    
    if (hsv->sat == MIN_COLOUR_VALUE) 
    {
        out_colour.red = out_colour.green = out_colour.blue = (uint8_t)(((uint32_t)hsv->val * MAX_RGB + 50) / 100);
        goto hsv_to_rgb_end;
    }

    uint16_t h = hsv->hue % 360;
    uint8_t region = h / 60;
    uint16_t remainder = (h % 60) * MAX_RGB / 60;

    s = ((uint32_t)hsv->sat * MAX_RGB + 50) / 100;
    v = ((uint32_t)hsv->val * MAX_RGB + 50) / 100;
    
    uint8_t p = (uint8_t)((v * (MAX_RGB - s)) / MAX_RGB);
    uint8_t q = (uint8_t)((v * (MAX_RGB - ((s * remainder) / MAX_RGB))) / MAX_RGB);
    uint8_t t = (uint8_t)((v * (MAX_RGB - ((s * (MAX_RGB - remainder)) / MAX_RGB))) / MAX_RGB);

    switch (region)
    {
        case 0:  
            out_colour.red = v; out_colour.green = t; out_colour.blue = p;
            break;
        case 1:
            out_colour.red = q; out_colour.green = v; out_colour.blue = p;
            break;
        case 2:
            out_colour.red = p; out_colour.green = v; out_colour.blue = t;
            break;
        case 3:
            out_colour.red = p; out_colour.green = q; out_colour.blue = v;
            break;
        case 4:
            out_colour.red = t; out_colour.green = p; out_colour.blue = v;
            break;
        default:
            out_colour.red = v; out_colour.green = p; out_colour.blue = q;
            break;
    }

hsv_to_rgb_end:
    return out_colour;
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

hsv_colour_t rgb_to_hsv(rgb_colour_t* rgb)
{
    hsv_colour_t out_colour;
    int32_t hue = MIN_COLOUR_VALUE;
    int32_t max_val = (int32_t)(max_value_3(rgb->red, rgb->green, rgb->blue));
    int32_t min_val = (int32_t)(min_value_3(rgb->red, rgb->green, rgb->blue));
    int32_t delta = max_val - min_val;

    out_colour.val = (uint8_t)((max_val * 100) / MAX_RGB);

    if (max_val == MIN_COLOUR_VALUE || delta == MIN_COLOUR_VALUE)
    {
        out_colour.sat = MIN_COLOUR_VALUE;
        out_colour.hue = MIN_COLOUR_VALUE;
        goto rgb_to_hsv_end;
    }

   out_colour.sat = (uint8_t)((delta * 100) / max_val);

    if (max_val == rgb->red)
    {
        hue = (60 * (rgb->green - rgb->blue)) / delta;
        if (hue < MIN_COLOUR_VALUE)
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

    out_colour.hue = (uint16_t)hue;

rgb_to_hsv_end:
    return out_colour;
}

hsv_colour_t* current_hsv_from_cli_request(void)
{
    return &led_colour_context.new_colour;
}

rgb_colour_t* current_rgb_from_cli_request(void)
{
    led_colour_context.rgb_colour = hsv_to_rgb(&led_colour_context.new_colour);
    return &led_colour_context.rgb_colour;
}

void rgb_from_cli_set(rgb_colour_t* colour)
{
    led_colour_context.new_colour = rgb_to_hsv(colour);
    update_rgb_pwm();
}

void hsv_from_cli_set(hsv_colour_t* colour)
{
    led_colour_context.new_colour = colour;
    update_rgb_pwm();
}
#endif