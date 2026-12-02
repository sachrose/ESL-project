#ifndef ESL_FEATURES_H
#define ESL_FEATURES_H

#if 1//ESTC_USB_CLI_ENABLED
#include "app_usbd.h"
#include "app_usbd_serial_num.h"
#include "app_usbd_cdc_acm.h"
#include "nordic_common.h"

#define CDC_ACM_COMM_INTERFACE  2
#define CDC_ACM_COMM_EPIN       NRF_DRV_USBD_EPIN3
#define CDC_ACM_DATA_INTERFACE  3
#define CDC_ACM_DATA_EPIN       NRF_DRV_USBD_EPIN4
#define CDC_ACM_DATA_EPOUT      NRF_DRV_USBD_EPOUT4

#define READ_SIZE     1
#define CMD_SIZE      16
#define LINE_OUT_SIZE 32

#define CMD_COUNT     4
#define MAX_ARGS      8 //If commands with different numbers of args are used, the max number of them will be used here. For now, it’s just my favorite number.
#define NO_ARGS       1
#define HSV_RGB_ARGS  4
#define COLOR_ARGS    7

#define RGB_FORMAT  true
#define HSV_FORMAT  false

#define INPUT_MODE  0
#define ESC_MODE    1
#define ARROW_MODE  2

#define CLEAR_LINE_SEQ      "\r\x1B[2K"
#define CLEAR_LINE_SEQ_LEN  (sizeof(CLEAR_LINE_SEQ) - 1) //5 bytes without '\0'


typedef enum
{
    SLEEP = 0,
    RECEIVING = 1,
    EXECUTION = 2,
    CLI_STATE_COUNT = 3
} cli_state_t;

typedef enum
{
    PORT_OPEN = 0,
    PORT_CLOSE = 1,
    RX_CHAR = 2,
    JUST_DO_IT = 3
} cli_event_t;

typedef enum
{
    UNKNOWN = 0,
    RANGE_RGB = 1,
    RANGE_HSV = 2,
    OVERFLOW_BUF = 3,
    CLI_ERROR_COUNT = 4
} cli_error_t;

typedef struct
{
    cli_state_t state;
    char rx_byte[READ_SIZE];
    char last_cmd[CMD_SIZE];
    char cmd_buffer[CMD_SIZE];
    uint8_t esc_state;
    uint8_t cmd_buf_idx;
    bool cmd_buf_overflow;
    volatile bool tx_done;
    volatile bool cmd_ready;
} cli_context_t;

typedef struct
{
    char* command_name;
    char* command_description;
    void (*handler)(char** command, uint32_t count);
} cli_command_t;

typedef void (*cli_state_handler_t)(cli_event_t event);

void esl_cli_process(void);
#endif

void hardware_init(void);



#endif