#ifndef ESL_TYPES_H
#define ESL_TYPES_H

#include <stdint.h>

#define ESL_DEVICE_ID   {6, 6, 1, 3}

#define MAX_HUE          359
#define MAX_SAT          100
#define MAX_VAL          100
#define MAX_RGB          255
#define MIN_COLOR_VALUE 0

#if 1//ESTC_USB_CLI_ENABLED
#define RGB_FORMAT  true
#define HSV_FORMAT  false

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

#if ESTC_USB_CLI_ENABLED
typedef enum
{
    EMPTY_DATA   = 0xFF,
    NAMED_DATA   = 0x01,
    DELETED_DATA = 0x00
} data_type_t;

typedef struct
{
    data_type_t type;         // 1B
    hsv_word_t color;        // 4B
    char name[USER_NAME_LEN]; // 11B
} user_color_t;

typedef user_color_t color_data_t;
#endif

#endif

