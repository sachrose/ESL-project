#include <stdio.h>
#include "nrf_cli.h"
#include "esl_features.h"
#include "esl_log.h"
#include "esl_led.h"
#include "esl_button.h"
#include "esl_eeprom.h"

static const uint16_t esl_device_id[ESL_LEDS_NUMBER] = ESL_DEVICE_ID;

#if ESTC_USB_CLI_ENABLED
static void esl_cli_init(save_color_callback_t save_color);
static void usb_ev_handler(app_usbd_class_inst_t const* p_inst, app_usbd_cdc_acm_user_event_t event);
static void esl_fsm_cli(cli_event_t event);
static void state_sleep_handler(cli_event_t event);
static void state_receiving_handler(cli_event_t event);
static void state_execution_handler(cli_event_t event);
static void cli_execute_command(char* command);

static void cmd_help(uint32_t argc, char **argv);
static void cmd_rgb(uint32_t argc, char **argv);
static void cmd_hsv(uint32_t argc, char **argv);
static void cmd_color(uint32_t argc, char **argv);

static void cmd_color_add_rgb(uint32_t argc, char **argv);
static void cmd_color_add_hsv(uint32_t argc, char **argv);
static void cmd_color_add_cur(uint32_t argc, char **argv);
static void cmd_color_del(uint32_t argc, char **argv);
static void cmd_color_apply(uint32_t argc, char **argv);
static void cmd_color_list(uint32_t argc, char **argv);
static void cmd_color_help(uint32_t argc, char **argv);

static void save_color(hsv_color_t color, char* name);
static bool parse_number(char* string, uint32_t min, uint32_t max, uint32_t* out_value);
static bool parse_color(char* const* numbers, bool is_rgb, void* out_ptr);
static void esl_cli_print_colour_values(char* format, uint16_t value_1, uint8_t value_2, uint8_t value_3);
static void esl_cli_print_line(char* output);
static void erase_input(void);

static cli_state_handler_t cli_state_handlers[CLI_STATE_COUNT] =
{
    state_sleep_handler,
    state_receiving_handler,
    state_execution_handler
};

static const cli_command_t commands_list[CMD_COUNT] = 
{
    {"RGB",   "RGB <red> <green> <blue> - the device sets current color to specified one. Use 'RGB' without specifying values to see the current ones.\r\n", cmd_rgb},
    {"HSV",   "HSV <hue> <saturation> <value> - the same with RGB, but color is specified in HSV.\r\n", cmd_hsv},
    {"color", "color - some func for color control. Use 'color --help' for flags.\r\n", cmd_color},
    {"help",  "help - print information about supported commands.\r\n", cmd_help}
};

static const cli_command_t cmd_color_flags_list[COLOR_ARGS] =
{
    {"-ar",    "color -ar <r> <g> <b> <color_name> - add rgb color to the list\r\n", cmd_color_add_rgb},
    {"-ah",    "color -ah <h> <s> <v> <color_name> - add hsv color to the list\r\n", cmd_color_add_hsv},
    {"-ac",    "color -ac <color_name> - add current color to the list\r\n", cmd_color_add_cur},
    {"-d",     "color -d <color_name> - delete color from the list\r\n", cmd_color_del},
    {"-a",     "color -a <color_name> - apply color\r\n", cmd_color_apply},
    {"-l",     "color -l - display the list of colors\r\n", cmd_color_list},
    {"--help", "color --help - display this help message\r\n", cmd_color_help},
};

static char* cli_errors_list[CLI_ERROR_COUNT] =
{
    [UNKNOWN] = "Error: Unknown command!\r\n",
    [RANGE_RGB] = "Error: R, G, B must be numbers in range 0..255\r\n",
    [RANGE_HSV] ="Error: H, S, V must be numbers in range 0..360, 0..100, 0..100\r\n",
    [OVERFLOW] = "Error: Input is too long.\r\n",
    [NO_EMPTY_SPACE] = "Error: No empty space\r\n",
    [NOT_FOUND] = "Error: color not found\r\n"
};

static cli_context_t cli_context =
{
    .state = SLEEP,
    .esc_state = INPUT_MODE,
    .cmd_buf_idx = 0,
    .cmd_buf_overflow = false,
    .tx_done = false,
    .cmd_ready = false
};

save_color_callback_t save_color_callback = NULL;

APP_USBD_CDC_ACM_GLOBAL_DEF(usb_cdc_acm,
                            usb_ev_handler,
                            CDC_ACM_COMM_INTERFACE,
                            CDC_ACM_DATA_INTERFACE,
                            CDC_ACM_COMM_EPIN,
                            CDC_ACM_DATA_EPIN,
                            CDC_ACM_DATA_EPOUT,
                            APP_USBD_CDC_COMM_PROTOCOL_NONE);

static user_color_t user_colors_cache[USER_COLOR_COUNT];

static void esl_cli_init(save_color_callback_t save_color)
{
    app_usbd_class_inst_t const * class_cdc_acm = app_usbd_cdc_acm_class_inst_get(&usb_cdc_acm);
    app_usbd_class_append(class_cdc_acm);

    save_color_callback = save_color;
    cli_read_handler(user_colors_cache);
}

static void usb_ev_handler(app_usbd_class_inst_t const* p_inst, app_usbd_cdc_acm_user_event_t event)
{
    switch (event)
    {
        case APP_USBD_CDC_ACM_USER_EVT_PORT_OPEN:
        {
            esl_fsm_cli(PORT_OPEN);
            break;
        }
        case APP_USBD_CDC_ACM_USER_EVT_PORT_CLOSE:
        {
            esl_fsm_cli(PORT_CLOSE);
            break;
        }
        case APP_USBD_CDC_ACM_USER_EVT_TX_DONE:
        {
            cli_context.tx_done = true;
            ESL_LOG_DEBUG("TX done");
            __SEV();
            break;
        }
        case APP_USBD_CDC_ACM_USER_EVT_RX_DONE:
            {
                ret_code_t ret;
                do
                {   
                    size_t size = app_usbd_cdc_acm_rx_size(&usb_cdc_acm);
                    if (size > 0)
                    {
                        esl_fsm_cli(RX_CHAR);
                    }
                    ret = app_usbd_cdc_acm_read(&usb_cdc_acm, cli_context.rx_byte, READ_SIZE);
                } while (ret == NRF_SUCCESS);
                break;
            }
        default:
            break;
    }
}

static void esl_fsm_cli(cli_event_t event)
{
    if (event == PORT_CLOSE)
    {
        cli_context.state = SLEEP;
        
        goto esl_fsm_cli_end;
    }    

    cli_state_handlers[cli_context.state](event);

esl_fsm_cli_end:
    return;
}

static void state_sleep_handler(cli_event_t event)
{
    if (event == PORT_OPEN)
    {
        cli_context.esc_state = INPUT_MODE;
        cli_context.cmd_buffer[0] = '\0';
        cli_context.cmd_buf_idx = 0;
        cli_context.tx_done = false;
        cli_context.cmd_ready = false;
        cli_context.cmd_buf_overflow = false;
        cli_context.state = RECEIVING;
        app_usbd_cdc_acm_read(&usb_cdc_acm, cli_context.rx_byte, READ_SIZE);
    }
}

static void state_receiving_handler(cli_event_t event)
{
    if (event == RX_CHAR)
    {
        char ch = *cli_context.rx_byte;

        if (cli_context.esc_state == ESC_MODE)
        {
            cli_context.esc_state = (ch == '[') ? ARROW_MODE : INPUT_MODE;
            goto state_receiving_handler_end;
        }
        else if (cli_context.esc_state == ARROW_MODE)
        {
            cli_context.esc_state = INPUT_MODE;

            if (ch == 'A' && cli_context.last_cmd[0] != '\0')
            {
                char line_buf[CMD_SIZE + CLEAR_LINE_SEQ_LEN];
                uint8_t tx_len = 0;
                
                if (cli_context.cmd_buf_idx > 0)
                {
                    memcpy(line_buf, CLEAR_LINE_SEQ, CLEAR_LINE_SEQ_LEN);
                    tx_len = CLEAR_LINE_SEQ_LEN;
                }
                               
                strcpy(cli_context.cmd_buffer, cli_context.last_cmd);
                uint8_t length = strlen(cli_context.cmd_buffer);
                cli_context.cmd_buf_idx = length;
                cli_context.cmd_buf_overflow = false;
                memcpy(&line_buf[tx_len], cli_context.cmd_buffer, length);
                app_usbd_cdc_acm_write(&usb_cdc_acm, line_buf, (length + tx_len));
            }
            else if (ch == 'B')
            {
                erase_input();
            }
            goto state_receiving_handler_end;
        }

        switch (ch)
        {
            case 0x1B:
            {
                cli_context.esc_state = ESC_MODE;
                goto state_receiving_handler_end;
            }
            case '\r':
            case '\n':
            {
                app_usbd_cdc_acm_write(&usb_cdc_acm, "\r\n", 2);
                if (cli_context.cmd_buf_idx > 0)
                {
                    cli_context.cmd_buffer[cli_context.cmd_buf_idx] = '\0';
                    cli_context.cmd_buf_idx = 0;
                    cli_context.cmd_ready = true;
                    cli_context.state = EXECUTION;
                }
                break;
            }
            case '\b':
            case 0x7F:
            {
                if (cli_context.cmd_buf_idx > 0)
                {
                    cli_context.cmd_buf_idx--;
                    cli_context.cmd_buf_overflow = false;
                    app_usbd_cdc_acm_write(&usb_cdc_acm, "\b \b", 3);
                }
                break;
            }
            default:
            {
                if (ch >= 0x20 && ch < 0x7F) // Только печатные ASCII-символы
                {
                    app_usbd_cdc_acm_write(&usb_cdc_acm, cli_context.rx_byte, READ_SIZE);
                    if (!cli_context.cmd_ready && cli_context.cmd_buf_idx < (CMD_SIZE - 1))
                    {
                        cli_context.cmd_buffer[cli_context.cmd_buf_idx++] = ch;
                    }
                    else
                    {
                        cli_context.cmd_buf_overflow = true;
                    }
                }
                break;
            }
        }
       
    }
state_receiving_handler_end:
    return;
}

static void state_execution_handler(cli_event_t event)
{   
    if (event ==  JUST_DO_IT)
    {
        if (cli_context.cmd_buf_overflow)
        {
            esl_cli_print_line(cli_errors_list[OVERFLOW]);
            cli_context.cmd_buf_idx = 0;
            cli_context.cmd_buf_overflow = false;
        }
        else
        {
            cli_execute_command(cli_context.cmd_buffer);
        }

        cli_context.cmd_ready = false;
        cli_context.state = RECEIVING;
    }
}

static void cli_execute_command(char* command)
{
    strcpy(cli_context.last_cmd, cli_context.cmd_buffer);
    
    uint32_t count = 0;
    char *all_args[MAX_ARGS] = {NULL};    
    char *arg = strtok(command, " ");
        
    while (arg != NULL && count < MAX_ARGS)
    {
        all_args[count++] = arg;
        arg = strtok(NULL, " ");
    }

    if (count == 0)
    {
        goto cli_execute_command_end;
    }

    for (uint32_t i = 0; i < CMD_COUNT; i++)
    {
        if (strcmp(all_args[0], commands_list[i].command_name) == 0)
        {
            commands_list[i].handler(count, all_args);
            goto cli_execute_command_end;
        }
    }

    esl_cli_print_line(cli_errors_list[UNKNOWN]);

cli_execute_command_end:
    return;
}

static void cmd_help(uint32_t argc, char** argv)
{
    if (argc != 1)
    {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto cmd_help_handler_end;
    }

    esl_cli_print_line("\t\tSupported commands:\r\n");
    for (uint32_t i = 0; i < CMD_COUNT; i++)
    {
        esl_cli_print_line(commands_list[i].command_description);
    }

cmd_help_handler_end:
    return;
}

static void cmd_rgb(uint32_t argc, char **argv)
{
    rgb_color_t rgb;

    if (argc == 1)
    {
        rgb = current_rgb_request();
        esl_cli_print_colour_values("RGB", rgb.red, rgb.green, rgb.blue);
        goto cmd_rgb_end;
    }
    
    if (argc != 4)
    {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto cmd_rgb_end;
    }

    if (PARSE_COLOR(&argv[1], &rgb))
    {
        rgb_set(&rgb);
    }
    else
    {
        esl_cli_print_line(cli_errors_list[RANGE_RGB]);
        goto cmd_rgb_end;
    }
    
cmd_rgb_end:
    return;
}

static void cmd_hsv(uint32_t argc, char **argv)
{
    hsv_color_t hsv;

    if (argc == 1)
    {
        hsv = current_hsv_request();
        esl_cli_print_colour_values("HSV", hsv.hue, hsv.sat, hsv.val);
        goto cmd_hsv_end;
    }

    if (argc != HSV_RGB_ARGS)
    {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto cmd_hsv_end;
    }

    if (PARSE_COLOR(&argv[1], &hsv))
    {
        hsv_set(&hsv); 
    }
    else
    {
        esl_cli_print_line(cli_errors_list[RANGE_HSV]);
        goto cmd_hsv_end;
    }   

cmd_hsv_end:
    return;
}

static void cmd_color(uint32_t argc, char **argv)
{
    if (argc < 2)
    {
        cmd_color_help(argc - 1, &argv[1]);
        goto cmd_color_end;
    }

    for (uint32_t i = 0; i < COLOR_ARGS; i++)
    {
        if (strcmp(argv[1], cmd_color_flags_list[i].command_name) == 0)
        {
            cmd_color_flags_list[i].handler(argc - 1, &argv[1]);
            goto cmd_color_end;
        }
    }
    
    esl_cli_print_line(cli_errors_list[UNKNOWN]);
    
cmd_color_end:
    return;
}

static void cmd_color_add_rgb(uint32_t argc, char **argv)
{
    rgb_color_t rgb;
    hsv_color_t hsv;

    if (argc != 5)
    {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto cmd_color_add_rgb_end;
    }
    
    if (PARSE_COLOR(&argv[1], &rgb))
    {
        hsv = rgb_to_hsv(&rgb);
        save_color(hsv, argv[argc - 1]);
    }
    else
    {
        esl_cli_print_line(cli_errors_list[RANGE_RGB]);
    }
    

cmd_color_add_rgb_end:
    return;
}

static void cmd_color_add_hsv(uint32_t argc, char **argv)
{
    hsv_color_t hsv;

    if (argc != 5)
    {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto cmd_color_add_hsv_end;
    }
    
    if(PARSE_COLOR(&argv[1], &hsv))
    {
        save_color(hsv, argv[argc - 1]);
    }
    else
    {
        esl_cli_print_line(cli_errors_list[RANGE_HSV]);
    }    

cmd_color_add_hsv_end:
    return;
}

static void cmd_color_add_cur(uint32_t argc, char **argv)
{
    if (argc != 2)
    {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto cmd_color_add_cur_end;
    }

    hsv_color_t hsv = current_hsv_request();
    save_color(hsv, argv[argc - 1]);

cmd_color_add_cur_end:
    return;
}

static void cmd_color_apply(uint32_t argc, char **argv)
{
    if (argc != 2)
    {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto cmd_color_apply_end;
    }

    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (user_colors_cache[i].type == NAMED_DATA && strcmp(argv[argc - 1], user_colors_cache[i].name) == 0)
        {
            hsv_set(&user_colors_cache[i].color);
            if (save_color_callback != NULL)
            {
                save_color_callback(&user_colors_cache[i].color, true);
            }
            esl_cli_print_line("Color applied!\r\n");
            goto cmd_color_apply_end;
        }
    }

    esl_cli_print_line(cli_errors_list[NOT_FOUND]);

cmd_color_apply_end:
    return;
}

static void cmd_color_del(uint32_t argc, char **argv)
{
    if (argc != 2) {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto cmd_color_del_end;
    }
    
    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (user_colors_cache[i].type == NAMED_DATA && strcmp(argv[argc - 1], user_colors_cache[i].name) == 0)
        {
            user_colors_cache[i].type = DELETED_DATA;
            if (save_color_callback != NULL)
            {
                save_color_callback(&user_colors_cache[i], false);
            }
            memset(&user_colors_cache[i], EMPTY_DATA, sizeof(user_color_t));

            esl_cli_print_line("Color deleted!\r\n");
            goto cmd_color_del_end;
        }
    }
    esl_cli_print_line(cli_errors_list[NOT_FOUND]);

cmd_color_del_end:
    return;
}

static void cmd_color_list(uint32_t argc, char **argv)
{
    if (argc != 1) {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto cmd_color_list_end;
    }

    bool is_empty = true;

    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (user_colors_cache[i].type == NAMED_DATA)
        {
            esl_cli_print_line(user_colors_cache[i].name);
            esl_cli_print_line("\r\n");
            is_empty = false;
        }
    }

    if (is_empty)
    {
        esl_cli_print_line("Color list is empty.\r\n");
    }

cmd_color_list_end:
    return;
}

static void cmd_color_help(uint32_t argc, char **argv)
{
    if (argc > 2)
    {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto cmd_color_help_end;
    }
    
    for (uint32_t i = 0; i < COLOR_ARGS; i++)
    {
        esl_cli_print_line(cmd_color_flags_list[i].command_description);
    }

cmd_color_help_end:
    return;    
}

static void save_color(hsv_color_t color, char* name)
{
    if (name == NULL)
    {
        esl_cli_print_line(cli_errors_list[UNKNOWN]);
        goto save_color_end;
    }

    if (strlen(name) >= USER_NAME_LEN)
    {
        esl_cli_print_line(cli_errors_list[OVERFLOW]);
        esl_cli_print_line("Max 10 chars!\r\n");
        goto save_color_end;
    }

    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (user_colors_cache[i].type == NAMED_DATA && strcmp(name, user_colors_cache[i].name) == 0)
        {
            esl_cli_print_line("Error: color with this name already exists!\r\n");
            goto save_color_end;
        }
    }
    
    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (user_colors_cache[i].type == EMPTY_DATA || user_colors_cache[i].type == DELETED_DATA)
        {
            memset(&user_colors_cache[i], 0, sizeof(color_data_t));
            user_colors_cache[i].type = NAMED_DATA;
            user_colors_cache[i].color = color;
            strncpy(user_colors_cache[i].name, name, USER_NAME_LEN - 1);
            user_colors_cache[i].name[USER_NAME_LEN - 1] = '\0';

            if (save_color_callback != NULL)
            {
                save_color_callback(&user_colors_cache[i], false);
            }

            esl_cli_print_line("New color saved!\r\n");
            goto save_color_end;
        }
    }
    esl_cli_print_line(cli_errors_list[NO_EMPTY_SPACE]);

save_color_end:
    return;
}

static bool parse_number(char* string, uint32_t min, uint32_t max, uint32_t* out_value)
{
    bool result = false;
    
    if (string == NULL || string[0] == '\0' || min > max || out_value == NULL)
    {
        goto parse_number_end;
    }

    uint32_t value = 0;

    for (uint32_t i = 0; string[i] != '\0'; i++)
    {
        if (string[i] < '0' || string[i] > '9')
        {
            goto parse_number_end;
        }
        
        value = value * 10 + (uint32_t)(string[i] - '0');

        if (value > max)
        {
            goto parse_number_end;
        }      
    }

    if (value < min)
    {
        goto parse_number_end;
    }

    *out_value = value;
    result = true;

parse_number_end:
    return result;
}

static bool parse_color(char* const* numbers, bool is_rgb, void* out_ptr)
{
    bool result = false;

    if (numbers == NULL || out_ptr == NULL)
    {
        goto parse_color_end;
    }
       
    uint32_t buf[3];
    uint32_t max_0 = is_rgb ? MAX_RGB : MAX_HUE;
    uint32_t max_1 = is_rgb ? MAX_RGB : MAX_SAT;
    uint32_t max_2 = is_rgb ? MAX_RGB : MAX_VAL;

    if (parse_number(numbers[0], MIN_COLOR_VALUE, max_0, &buf[0]) &&
        parse_number(numbers[1], MIN_COLOR_VALUE, max_1, &buf[1]) &&
        parse_number(numbers[2], MIN_COLOR_VALUE, max_2, &buf[2]))
    {
        if (is_rgb)
        {
            rgb_color_t* rgb = (rgb_color_t*)out_ptr;
            rgb->red   = (uint8_t)buf[0];
            rgb->green = (uint8_t)buf[1];
            rgb->blue  = (uint8_t)buf[2];
        }
        else
        {
            hsv_color_t* hsv = (hsv_color_t*)out_ptr;
            hsv->hue = (uint16_t)buf[0];
            hsv->sat = (uint8_t)buf[1];
            hsv->val = (uint8_t)buf[2];
        }
        result = true;
    }

parse_color_end:
    return result;
}

static void esl_cli_print_line(char* output)
{
    uint32_t length = strlen(output);
    if (length == 0)
    {
        goto esl_cli_print_line_end;
    }

    cli_context.tx_done = false;
    while (app_usbd_cdc_acm_write(&usb_cdc_acm, output, length) == NRF_ERROR_BUSY)
    {
        while (app_usbd_event_queue_process())
        {
            /* Nothing to do */
        }
    }
    __SEV();
esl_cli_print_line_end:
    return;
}

static void esl_cli_print_colour_values(char* format, uint16_t value_1, uint8_t value_2, uint8_t value_3)
{
    static char tx_buf[LINE_OUT_SIZE];

    uint32_t line = snprintf(tx_buf, sizeof(tx_buf), "%s: [%d %d %d]\r\n", format, value_1, value_2, value_3);
    
    if (line > 0)
    {
        esl_cli_print_line(tx_buf);
    }
    __SEV();
}

static void erase_input(void)
{
    if (cli_context.cmd_buf_idx > 0)
    {
        app_usbd_cdc_acm_write(&usb_cdc_acm, CLEAR_LINE_SEQ, CLEAR_LINE_SEQ_LEN);
        cli_context.cmd_buf_idx = 0;
    }
    cli_context.cmd_buf_overflow = false;
}

void esl_cli_process(void)
{
    if (cli_context.state == EXECUTION && cli_context.cmd_ready)
    {
        ESL_LOG_INFO("Executing command: %s", cli_context.cmd_buffer);
        __SEV();
        esl_fsm_cli(JUST_DO_IT);
    }   
}

#endif

void hardware_init(void)
{
    log_init();

#if ESTC_USB_CLI_ENABLED
    esl_cli_init(state_write_handler);
#endif  
    
    app_timer_init();
    
    esl_button_config(view_current_color, change_mode, start_editing, stop_editing);
 
    hsv_word_t start_color =
    {
        .hue = ESL_DEFAULT_HUE(esl_device_id[2], esl_device_id[3]),
        .sat = ESL_DEFAULT_SATURATION,
        .val = ESL_DEFAULT_VALUE
    };
    manual_read_handler(&start_color);
    esl_pwm_led_config(start_color, state_write_handler);
}