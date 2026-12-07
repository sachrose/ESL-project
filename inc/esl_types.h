#ifndef ESL_TYPES_H
#define ESL_TYPES_H

#include <stdint.h>
#include <stdbool.h>

#define ESL_DEVICE_ID   {6, 6, 1, 3}

#define MAX_HUE          359
#define MAX_SAT          100
#define MAX_VAL          100
#define MAX_RGB          255
#define MIN_COLOR_VALUE  0

#if ESTC_USB_CLI_ENABLED
#define USER_COLOR_COUNT  10
#define USER_NAME_LEN     11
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

typedef void (*save_color_callback_t)(void* new_color, bool is_manual);

#if ESTC_USB_CLI_ENABLED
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