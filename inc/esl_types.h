#ifndef ESL_TYPES_H
#define ESL_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

#define ESL_LEDS_NUMBER 4
#define ESL_DEVICE_ID   {6, 6, 1, 3}

#define MAX_HUE          359
#define MAX_SAT          100
#define MAX_VAL          100
#define MAX_RGB          255
#define MIN_COLOR_VALUE  0

#define ESL_DEFAULT_HUE(a, b)   ((uint16_t)((MAX_HUE * ((a) * 10 + (b)) + 50) / 100))
#define ESL_DEFAULT_SATURATION  MAX_SAT
#define ESL_DEFAULT_VALUE       MAX_VAL

#if ESTC_USB_CLI_ENABLED
#define READ_SIZE   1

#define USER_COLOR_COUNT    10
#define USER_NAME_LEN       11
#endif

typedef struct
{
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} rgb_color_t;

typedef struct
{
    uint16_t hue;
    uint8_t  sat;
    uint8_t  val;
} hsv_color_t;

typedef hsv_color_t hsv_word_t;

typedef void (*save_color_callback_t)(void* new_color, bool is_one_word);

#if ESTC_USB_CLI_ENABLED
typedef enum
{
    PORT_OPEN = 0,
    PORT_CLOSE,
    RX_CHAR,
    JUST_DO_IT,
    NONE
} esl_usb_cdc_evt_t;

typedef esl_usb_cdc_evt_t cli_event_t;

typedef enum
{
    EMPTY_DATA   = 0xFF,
    NAMED_DATA   = 0x01,
    DELETED_DATA = 0x00
} data_type_t;

typedef struct
{
    char name[USER_NAME_LEN]; // 11
    data_type_t type;         // 1
    hsv_word_t color;         // 4
} user_color_t;

typedef user_color_t color_data_t;
#endif

#endif