#include "nrf_cli.h"
#include "esl_usb_cdc.h"
#include "esl_cli.h"
#include "esl_cli_cmds.h"
#include "esl_log.h"
#include "esl_led_ctrl.h"
#include "esl_color.h"
#include "esl_button.h"
#include "esl_nvm.h"

static void esl_cli_ev_handler(esl_usb_cdc_evt_t event, char rx_char);
static void esl_fsm_cli(cli_event_t event);
static void arrow_mode_handler(char ch);
static void tab_mode_handler(void);
static void state_sleep_handler(cli_event_t event);
static void state_receiving_handler(cli_event_t event);
static void state_execution_handler(cli_event_t event);
static void cli_execute_command(char* command);
static void erase_input(void);

static cli_state_handler_t cli_state_handlers[CLI_STATE_COUNT] =
{
    state_sleep_handler,
    state_receiving_handler,
    state_execution_handler
};

static char* cli_errors_list[CLI_ERROR_COUNT] =
{
    [UNKNOWN] = "Error: Unknown command!\r\n",
    [OVERFLOW] = "Error: Input is too long.\r\n",
};

static cli_context_t cli_context = CLI_CONTEXT_DEFAULT;

static void esl_cli_ev_handler(esl_usb_cdc_evt_t event, char rx_char)
{
    switch (event)
    {
        case PORT_OPEN:
        case PORT_CLOSE:
        {
            cli_context.port_evt = event;
            break;
        }
        case RX_CHAR:
        {
            uint8_t next_write = (cli_context.rx_write + 1) & RX_QUEUE_MASK;
            if (next_write != cli_context.rx_read)
            {
                cli_context.rx_queue[cli_context.rx_write] = rx_char;
                cli_context.rx_write = next_write;
            }
            break;
        }
        default:
        {
            break;
        }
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
        cli_context.cmd_ready = false;
        cli_context.cmd_buf_overflow = false;
        cli_context.state = RECEIVING;
    }
}

static void state_receiving_handler(cli_event_t event)
{
    if (event == RX_CHAR)
    {
        char ch = *cli_context.rx_char;

        if (cli_context.esc_state == ESC_MODE)
        {
            cli_context.esc_state = (ch == '[') ? ARROW_MODE : INPUT_MODE;
            goto state_receiving_handler_end;
        }
        else if (cli_context.esc_state == ARROW_MODE)
        {
            cli_context.esc_state = INPUT_MODE;

            arrow_mode_handler(ch);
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
                esl_usb_cdc_write_buf("\r\n", 2);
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
                    esl_usb_cdc_write_buf("\b \b", 3);
                }
                break;
            }
            case '\t':
            {
                tab_mode_handler();
                break;
            }
            default:
            {
                if (ch >= 0x20 && ch < 0x7F) // Только печатные ASCII-символы
                {
                    esl_usb_cdc_write_buf(cli_context.rx_char, READ_SIZE);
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

static void arrow_mode_handler(char ch)
{
    if (ch == 'A' && cli_context.last_cmd[0] != '\0')
    {
        char line_buf[CMD_SIZE + CLEAR_LINE_SEQ_LEN];
        uint32_t input_length = 0;

        if (cli_context.cmd_buf_idx > 0)
        {
            memcpy(line_buf, CLEAR_LINE_SEQ, CLEAR_LINE_SEQ_LEN);
            input_length = CLEAR_LINE_SEQ_LEN;
        }

        strcpy(cli_context.cmd_buffer, cli_context.last_cmd);
        uint32_t length = strlen(cli_context.cmd_buffer);
        cli_context.cmd_buf_idx = length;
        cli_context.cmd_buf_overflow = false;

        memcpy(&line_buf[input_length], cli_context.cmd_buffer, length);
        esl_usb_cdc_write_buf(line_buf, (length + input_length));
    }
    else if (ch == 'B')
    {
        erase_input();
    }
}

static void tab_mode_handler(void)
{
    uint32_t input_length = cli_context.cmd_buf_idx;
    uint32_t match_count = 0;
    const char* matched_cmd_name = NULL;

    if ((input_length == 0) || (cli_context.cmd_list == NULL))
    {
        goto tab_mode_handler_end;
    }

    for (uint32_t i = 0; i < cli_context.cmd_count; i++)
    {
        if (strncmp(cli_context.cmd_buffer, cli_context.cmd_list[i].command_name, input_length) == 0)
        {
            match_count++;
            matched_cmd_name = cli_context.cmd_list[i].command_name;
        }
    }

    if (match_count == 1)
    {
        uint32_t full_len = strlen(matched_cmd_name);
        if (full_len > input_length && full_len < (CMD_SIZE - 1))
        {
            const char* tail = &matched_cmd_name[input_length];
            strcpy(&cli_context.cmd_buffer[input_length], tail);
            cli_context.cmd_buf_idx = full_len;
            esl_cli_print(tail);
        }
    }
    else if (match_count > 1)
    {
        cli_context.cmd_buffer[input_length] = '\0';
        esl_usb_cdc_write_buf("\r\n", 2);
        for (uint32_t i = 0; i < cli_context.cmd_count; i++)
        {
            if (strncmp(cli_context.cmd_buffer, cli_context.cmd_list[i].command_name, input_length) == 0)
            {
                esl_cli_print(cli_context.cmd_list[i].command_name);
                esl_cli_print("  ");
            }
        }

        esl_usb_cdc_write_buf("\r\n", 2);
        esl_cli_print(cli_context.cmd_buffer);
    }

tab_mode_handler_end:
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
    if ((cli_context.cmd_list == NULL) || (cli_context.cmd_count == 0))
    {
        goto cli_execute_command_end;
    }
    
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

    for (uint32_t i = 0; i < cli_context.cmd_count; i++)
    {
        if (strcmp(all_args[0], cli_context.cmd_list[i].command_name) == 0)
        {
            cli_context.cmd_list[i].handler(count, all_args);
            goto cli_execute_command_end;
        }
    }

    esl_cli_print(cli_errors_list[UNKNOWN]);

cli_execute_command_end:
    return;
}

static void erase_input(void)
{
    if (cli_context.cmd_buf_idx > 0)
    {
        esl_usb_cdc_write_buf(CLEAR_LINE_SEQ, CLEAR_LINE_SEQ_LEN);
        cli_context.cmd_buf_idx = 0;
    }
    cli_context.cmd_buf_overflow = false;
}

void esl_cli_init(save_color_callback_t save_color)
{
    cli_context.state     = SLEEP;
    cli_context.esc_state = INPUT_MODE;

    esl_usb_cdc_init(esl_cli_ev_handler);

    esl_cli_cmds_init(save_color);
}

void esl_cli_process(void)
{
    if (cli_context.port_evt != NONE)
    {
        cli_event_t event = cli_context.port_evt;
        cli_context.port_evt = NONE;
        esl_fsm_cli(event);
    }

    while (cli_context.rx_write != cli_context.rx_read)
    {
        cli_context.rx_char[0] = cli_context.rx_queue[cli_context.rx_read];
        cli_context.rx_read = (cli_context.rx_read + 1) & RX_QUEUE_MASK;

        esl_fsm_cli(RX_CHAR);

        if (cli_context.cmd_ready)
        {
            esl_fsm_cli(JUST_DO_IT);
        }
    }
}

void esl_cli_print(const char* output)
{
    esl_usb_cdc_write(output);
}

void esl_cli_cmds_reg(const cli_command_t* cmd_list, uint32_t cmd_count)
{
    cli_context.cmd_list  = cmd_list;
    cli_context.cmd_count = cmd_count;
}