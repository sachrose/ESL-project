#include "esl_led_ctrl.h"
#include "esl_color.h"
#include "esl_pwm.h"
#include "esl_log.h"

static void esl_fsm_led(led_event_t event);
static void change_mode_handler(led_state_t new_state);
static void pwm_ticks_handler(void);
static void pwm_0_tick_handler(void* p_context);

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
    .log_counter = 0,
    .phase.status = false,
    .phase.hue = false,
    .phase.sat = false,
    .phase.val = false,
    .status_duty = MIN_COLOR_VALUE,
    .state = VIEWING,   
    .btn_event = LED_EVENT_COUNT,
    .tick_event = false,
    .is_editing = false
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

    led_color_context.rgb_color = hsv_to_rgb(&led_color_context.new_color);

    update_rgb_pwm(led_color_context.rgb_color);

    led_color_context.log_counter++;
    if (led_color_context.log_counter == LOG_TICK)
    {
        esl_log_color_hsv(led_event_names[START_EDITING], &led_color_context.new_color);
        led_color_context.log_counter = 0;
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

static void pwm_0_tick_handler(void * p_context)
{
    led_color_context.tick_event = true;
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

void esl_led_init(hsv_color_t start_color, save_color_callback_t save_color)
{          
    led_pwm_init();

    app_timer_create(&pwm_0_tick, APP_TIMER_MODE_REPEATED, pwm_0_tick_handler);

    led_color_context.save_color_callback = save_color;
    led_color_context.current_color = start_color;
    led_color_context.new_color = start_color;
    led_color_context.rgb_color = hsv_to_rgb(&led_color_context.new_color);

    update_rgb_pwm(led_color_context.rgb_color);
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

#if ESTC_USB_CLI_ENABLED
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
    if (color == NULL)
    {
        esl_log_error("NULL pointer!");
        goto rgb_set_end;
    }

    led_color_context.rgb_color = *color;
    led_color_context.new_color = led_color_context.current_color = rgb_to_hsv(color);
    update_rgb_pwm(led_color_context.rgb_color);

    if (led_color_context.save_color_callback != NULL)
    {
        led_color_context.save_color_callback(&led_color_context.new_color, true);
    }

rgb_set_end:
    return;
}

void hsv_set(hsv_color_t* color)
{
    if (color == NULL)
    {
        esl_log_error("NULL pointer!");
        goto hsv_set_end;
    }
    
    led_color_context.new_color = led_color_context.current_color = *color;
    led_color_context.rgb_color = hsv_to_rgb(color);
    update_rgb_pwm(led_color_context.rgb_color);

    if (led_color_context.save_color_callback != NULL)
    {
        led_color_context.save_color_callback(&led_color_context.new_color, true);
    }

hsv_set_end:
    return;
}

#endif