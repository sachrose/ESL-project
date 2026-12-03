#include <stdio.h>
#include "esl_features.h"
#include "esl_log.h"
#include "esl_button.h"
#include "esl_eeprom.h"

static const uint16_t esl_device_id[ESL_LEDS_NUMBER] = ESL_DEVICE_ID;

#if ESTC_USB_CLI_ENABLED
static user_colour_t user_colors[USER_COLOUR_COUNT];

static bool parse_colour(char* const* numbers, bool is_rgb, void* out_ptr);
static bool parse_number(char* string, uint32_t min, uint32_t max, uint32_t* out_value);

static void cmd_colour_handler(char** command, uint32_t count);
static void cli_colour_flag_handler(char* flag, char* name);
static void cli_colour_flag_and_values_handler(char* flag, char** values, char* name);
static void save_colour_from_cli(hsv_colour_t colour, char* name);

static void cli_init(void);
static void usb_ev_handler(app_usbd_class_inst_t const * p_inst, app_usbd_cdc_acm_user_event_t event);

static void esl_fsm_cli(cli_event_t event);
static void state_sleep_handler(cli_event_t event);
static void state_receiving_handler(cli_event_t event);
static void state_execution_handler(cli_event_t event);

static void cli_execute_command(char* command);
static void cmd_rgb_handler(char** command, uint32_t count);
static void cmd_hsv_handler(char** command, uint32_t count);
static void cmd_help_handler(char** command, uint32_t count);

static void esl_cli_print(char* string);
static void erase_input(void);

static cli_state_handler_t cli_state_handlers[CLI_STATE_COUNT] =
{
    state_sleep_handler,
    state_receiving_handler,
    state_execution_handler
};

static const cli_command_t commands_list[CMD_COUNT] = 
{
    {"RGB", "RGB <red> <green> <blue> - the device sets current colour to specified one. Use 'RGB' without specifying values to see the current ones.\r\n", cmd_rgb_handler},
    {"HSV", "HSV <hue> <saturation> <value> - the same with RGB, but colour is specified in HSV.\r\n", cmd_hsv_handler},
    {"colour", "colour -ar <r> <g> <b> <colour_name> | -ah <h> <s> <v> <colour_name> | -ac <colour_name> | -d <colour_name> | -a <colour_name> | -l | --help - print info about supported flags.\r\n", cmd_colour_handler},
    {"help", "help - print information about supported commands.\r\n", cmd_help_handler}
};

static char* colour_flag_list[COLOUR_ARGS] =
{
    "-ar,\tadd rgb colour to the list\r\n",
    "-ah,\tadd hsv colour to the list\r\n",
    "-ac,\tadd current colour to the list\r\n",
    "-d,\tdelete colour from the list\r\n",
    "-a,\tapply colour\r\n",
    "-l,\tdisplay the list of colors\r\n",
    "--help\tdisplay this help message\r\n",
};

static char* cli_errors_list[CLI_ERROR_COUNT] =
{
    [UNKNOWN] = "Error: Unknown command!\r\n",
    [RANGE_RGB] = "Error: R, G, B must be numbers in range 0..255\r\n",
    [RANGE_HSV] ="Error: H, S, V must be numbers in range 0..360, 0..100, 0..100\r\n",
    [OVERFLOW] = "Error: Input is too long.\r\n",
    [NO_EMPTY_SPACE] = "Error: No empty space. Use 'colour -l' and 'colour -d <name>'\r\n",
    [NOT_FOUND] = "Error: Colour not found\r\n"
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

APP_USBD_CDC_ACM_GLOBAL_DEF(usb_cdc_acm,
                            usb_ev_handler,
                            CDC_ACM_COMM_INTERFACE,
                            CDC_ACM_DATA_INTERFACE,
                            CDC_ACM_COMM_EPIN,
                            CDC_ACM_DATA_EPIN,
                            CDC_ACM_DATA_EPOUT,
                            APP_USBD_CDC_COMM_PROTOCOL_NONE);

static void cli_init(void)
{
    app_usbd_class_inst_t const * class_cdc_acm = app_usbd_cdc_acm_class_inst_get(&usb_cdc_acm);
    app_usbd_class_append(class_cdc_acm);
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
            esl_cli_print(cli_errors_list[OVERFLOW]);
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
        
    while (arg != NULL)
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
            commands_list[i].handler(all_args, count);
            goto cli_execute_command_end;
        }
    }

    esl_cli_print(cli_errors_list[UNKNOWN]);

cli_execute_command_end:
    return;
}

static void cli_print_colour_values(char* format, uint16_t value_1, uint8_t value_2, uint8_t value_3)
{
    static char tx_buf[LINE_OUT_SIZE];

    uint32_t line = snprintf(tx_buf, sizeof(tx_buf), "%s: [%d %d %d]\r\n", format, value_1, value_2, value_3);
    
    if (line > 0)
    {
        esl_cli_print(tx_buf);
    }
}

static void cmd_rgb_handler(char** command, uint32_t count)
{
    rgb_colour_t rgb;
    
    if (count == 1)
    {
        rgb = current_rgb_from_cli_request();
        cli_print_colour_values("RGB", (uint16_t)rgb.red, rgb.green, rgb.blue);
        goto cmd_rgb_handler_end;
    }
    
    if (count != HSV_RGB_ARGS)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_rgb_handler_end;
    }

    if (PARSE_COLOUR(command + 1, &rgb))
    {
        rgb_from_cli_set(&rgb);
    }
    else
    {
        esl_cli_print(cli_errors_list[RANGE_RGB]);
    }

cmd_rgb_handler_end:
    return;
}

static void cmd_hsv_handler(char** command, uint32_t count)
{
    hsv_colour_t hsv;

    if (count == 1)
    {
        hsv = current_hsv_from_cli_request();
        cli_print_colour_values("HSV", hsv.hue, hsv.sat, hsv.val);
        goto cmd_hsv_handler_end;
    }
    
    if (count != HSV_RGB_ARGS)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_hsv_handler_end;
    }


    if (PARSE_COLOUR(command + 1, &hsv))
    {
        hsv_from_cli_set(&hsv); 
    }
    else
    {
        esl_cli_print(cli_errors_list[RANGE_HSV]);
    } 

cmd_hsv_handler_end:
    return;
}

static void cmd_colour_handler(char** command, uint32_t count)
{   
    char* flag;
    char* name;

    if (count == 1)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        esl_cli_print("Try <colour --help> to see information about supported flags.\r\n");
        goto cmd_colour_handler_end;
    }

    flag = command[1];
    switch (count)
    {
    case 2:
    {
        if (strcmp(flag, "-l") == 0)
        {    
            bool is_empty = true;

            for (uint32_t i = 0; i < USER_COLOUR_COUNT; i++)
            {
                if (user_colors[i].type == NAMED_DATA)
                {
                    esl_cli_print(user_colors[i].name);
                    esl_cli_print("\r\n");
                    is_empty = false;
                }
            }

            if (is_empty)
            {
                esl_cli_print("Colour list is empty.\r\n");
            }
        }
        else if (strcmp(flag, "--help") == 0)
        {
            for (uint32_t i = 0; i < COLOUR_ARGS; i++)
            {
                esl_cli_print(colour_flag_list[i]);
            }
        }
        else
        {
            esl_cli_print(cli_errors_list[UNKNOWN]);
        }
        break;
    }
    case 3:
    {
        if (strlen(command[count - 1]) > USER_NAME_LEN)
        {
            esl_cli_print(cli_errors_list[OVERFLOW]);
            break;
        }
        name = command[count - 1];
        cli_colour_flag_handler(flag, name);
        break;
    }
    case 6:
    {
        if (strlen(command[count - 1]) > USER_NAME_LEN)
        {
            esl_cli_print(cli_errors_list[OVERFLOW]);
            break;
        }
        name = command[count - 1];
        cli_colour_flag_and_values_handler(flag, command + 2, name);
        break;
    }
    default:
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        break;
    }
    }
   
cmd_colour_handler_end:
    return;
}

static void cli_colour_flag_handler(char* flag, char* name)
{  
    if (strcmp(flag, "-ac") == 0)
    {
        hsv_colour_t hsv = current_hsv_from_cli_request();
        save_colour_from_cli(hsv, name);
    }  
    else if (strcmp(flag, "-d") == 0)
    {
        for (uint32_t i = 0; i < USER_COLOUR_COUNT; i++)
        {
            if (strcmp(name, user_colors[i].name) == 0 && user_colors[i].type == NAMED_DATA)
            {
                user_colors[i].type = DELETED_DATA;
                esl_cli_print("Colour deleted!\r\n");
                goto cli_colour_flag_handler_end;
            }
        }
        esl_cli_print(cli_errors_list[NOT_FOUND]);
    }
    else if (strcmp(flag, "-a") == 0)
    {
        for (uint32_t i = 0; i < USER_COLOUR_COUNT; i++)
        {
            if (strcmp(name, user_colors[i].name) == 0 && user_colors[i].type == NAMED_DATA)
            {
                hsv_from_cli_set(&user_colors[i].colour);
                esl_cli_print("Colour applied!\r\n");
                goto cli_colour_flag_handler_end;
            }
        }
        esl_cli_print(cli_errors_list[NOT_FOUND]);
    }   
    else
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
    }
    

cli_colour_flag_handler_end:
    return;
}

static void cli_colour_flag_and_values_handler(char* flag, char** values, char* name)
{
    rgb_colour_t rgb;
    hsv_colour_t hsv;

    ESL_LOG_DEBUG("First value: %s", values[0]);

    if (strcmp(flag, "-ar") == 0 && PARSE_COLOUR(values, &rgb))
    {
        hsv = rgb_to_hsv(&rgb);
        save_colour_from_cli(hsv, name);
    }   
    else if (strcmp(flag, "-ah") == 0 && PARSE_COLOUR(values, &hsv))
    {
        save_colour_from_cli(hsv, name);
    }
    else
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
    }
}

static void save_colour_from_cli(hsv_colour_t colour, char* name)
{
    if (name == NULL)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto save_colour_from_cli_end;
    }

    for (uint32_t i = 0; i < USER_COLOUR_COUNT; i++)
    {
        if (strcmp(name, user_colors[i].name) == 0 && user_colors[i].type == NAMED_DATA)
        {
            esl_cli_print("Error: Colour with this name already exists!\r\n");
            goto save_colour_from_cli_end;
        }
    }
    
    for (uint32_t i = 0; i < USER_COLOUR_COUNT; i++)
    {
        if (user_colors[i].type == EMPTY_DATA || user_colors[i].type == DELETED_DATA)
        {
            user_colors[i].type = NAMED_DATA;
            user_colors[i].colour = colour;
            strncpy(user_colors[i].name, name, USER_NAME_LEN - 1);
            user_colors[i].name[USER_NAME_LEN - 1] = '\0';
            esl_cli_print("New colour saved!\r\n");
            goto save_colour_from_cli_end;
        }
    }
    esl_cli_print(cli_errors_list[NO_EMPTY_SPACE]);
save_colour_from_cli_end:
    return;
}

static void cmd_help_handler(char** command, uint32_t count)
{
    if (count != 1)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_help_handler_end;
    }

    esl_cli_print("\t\tSupported commands:\r\n");
    for (uint32_t i = 0; i < CMD_COUNT; i++)
    {
        esl_cli_print(commands_list[i].command_description);
    }

cmd_help_handler_end:
    return;
}

static void esl_cli_print(char* string)
{
    uint32_t length = strlen(string);
    if (length == 0)
    {
        goto esl_cli_print_end;
    }

    cli_context.tx_done = false;
    while (app_usbd_cdc_acm_write(&usb_cdc_acm, string, length) == NRF_ERROR_BUSY)
    {
        while (app_usbd_event_queue_process())
        {
            /* Nothing to do */
        }
    }
esl_cli_print_end:
    return;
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
        esl_fsm_cli(JUST_DO_IT);
    }   
}
#endif

void hardware_init(void)
{
    log_init();
    ESL_LOG_INFO(">hardware_init()");

#if ESTC_USB_CLI_ENABLED
       cli_init();
#endif

    app_timer_init();
    ESL_LOG_DEBUG("Init the LF clock for USB, init app timer - End");

    esl_button_config(view_current_colour, change_mode, start_editing, stop_editing);
    ESL_LOG_DEBUG("Init button - End");
 
    hsv_word_t start_colour =
    {
        .hue = ESL_DEFAULT_HUE(esl_device_id[2], esl_device_id[3]),
        .sat = ESL_DEFAULT_SATURATION,
        .val = ESL_DEFAULT_VALUE
    };
    state_read_handler(&start_colour);
    esl_pwm_led_config(start_colour, state_write_handler);
    ESL_LOG_DEBUG("Init PWM - End");

    ESL_LOG_INFO("<hardware_init()");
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

static bool parse_colour(char* const* numbers, bool is_rgb, void* out_ptr)
{
    bool result = false;

    if (numbers == NULL || out_ptr == NULL)
    {
        goto parse_colour_end;
    }
       
    uint32_t buf[3];
    uint32_t max_0 = is_rgb ? MAX_RGB : MAX_HUE;
    uint32_t max_1 = is_rgb ? MAX_RGB : MAX_SAT;
    uint32_t max_2 = is_rgb ? MAX_RGB : MAX_VAL;

    if (parse_number(numbers[0], MIN_COLOUR_VALUE, max_0, &buf[0]) &&
        parse_number(numbers[1], MIN_COLOUR_VALUE, max_1, &buf[1]) &&
        parse_number(numbers[2], MIN_COLOUR_VALUE, max_2, &buf[2]))
    {
        if (is_rgb)
        {
            rgb_colour_t* rgb = (rgb_colour_t*)out_ptr;
            rgb->red   = (uint8_t)buf[0];
            rgb->green = (uint8_t)buf[1];
            rgb->blue  = (uint8_t)buf[2];
        }
        else
        {
            hsv_colour_t* hsv = (hsv_colour_t*)out_ptr;
            hsv->hue = (uint16_t)buf[0];
            hsv->sat = (uint8_t)buf[1];
            hsv->val = (uint8_t)buf[2];
        }
        result = true;
    }

parse_colour_end:
    return result;
}
