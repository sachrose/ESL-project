#ifndef ESL_CLI_H
#define ESL_CLI_H

#if ESTC_USB_CLI_ENABLED

#include "esl_types.h"

#define RX_QUEUE_SIZE   64
#define RX_QUEUE_MASK   (RX_QUEUE_SIZE - 1)
#define CMD_SIZE        32
#define MAX_ARGS        8                   //For now, it’s just my favorite number.

#define CLEAR_LINE_SEQ      "\r\x1B[2K"
#define CLEAR_LINE_SEQ_LEN  (sizeof(CLEAR_LINE_SEQ) - 1)

#define CLI_CONTEXT_DEFAULT         \
{                                   \
    .cmd_list         = NULL,       \
    .cmd_count        = 0,          \
    .state            = SLEEP,      \
    .esc_state        = INPUT_MODE, \
    .cmd_buf_idx      = 0,          \
    .rx_write         = 0,          \
    .rx_read          = 0,          \
    .port_evt         = NONE,       \
    .cmd_buf_overflow = false,      \
    .cmd_ready        = false       \
}

typedef void (*cli_state_handler_t)(cli_event_t event);
typedef void (*cmd_handler_t)(uint32_t argc, char** argv);

typedef enum
{
    SLEEP = 0,
    RECEIVING = 1,
    EXECUTION = 2,
    CLI_STATE_COUNT = 3
} cli_state_t;

typedef struct
{
    const char* command_name;
    const char* command_description;
    cmd_handler_t handler;
} cli_command_t;

typedef enum
{
    INPUT_MODE = 0,
    ESC_MODE,
    ARROW_MODE
}cli_esc_mode_t;

typedef struct
{
    const cli_command_t* cmd_list;  // 
    uint32_t cmd_count;             //
    char rx_queue[RX_QUEUE_SIZE];   //ring buffer for receiving from USB
    char cmd_buffer[CMD_SIZE];      //current typing command
    char last_cmd[CMD_SIZE];        //
    char rx_char[READ_SIZE];        //current typing char
    cli_state_t state;              //for fsm
    cli_esc_mode_t esc_state;       //...
    uint8_t cmd_buf_idx;            //
    volatile cli_event_t port_evt;  //true - open false - close
    volatile uint8_t rx_write;      //write to rx_queue from ISR
    volatile uint8_t rx_read;       //read from rx_queue
    bool cmd_buf_overflow;          //
    bool cmd_ready;                 //
} cli_context_t;

typedef enum
{
    UNKNOWN = 0,
    RANGE_RGB,
    RANGE_HSV,
    NO_EMPTY_SPACE,
    OVERFLOW,
    NOT_FOUND,
    CLI_ERROR_COUNT
} cli_error_t;

void esl_cli_init(save_color_callback_t save_color);

void esl_cli_process(void);

void esl_cli_print(const char* str);

void esl_cli_cmds_reg(const cli_command_t* cmd_list, uint32_t cmd_count);

#endif //ESTC_USB_CLI_ENABLED

#endif //ESL_CLI_H