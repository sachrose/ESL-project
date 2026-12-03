#ifndef ESL_TYPES_H
#define ESL_TYPES_H

#include <stdint.h>

#define ESL_DEVICE_ID   {6, 6, 1, 3}

#define MAX_HUE          359
#define MAX_SAT          100
#define MAX_VAL          100
#define MAX_RGB          255
#define MIN_COLOUR_VALUE 0

#if ESTC_USB_CLI_ENABLED
#define RGB_FORMAT  true
#define HSV_FORMAT  false

#define USER_NAME_LEN    11
#endif

typedef struct
{
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} rgb_colour_t;

#if ESTC_USB_CLI_ENABLED
typedef struct {
    rgb_colour_t rgb;
    uint8_t padding;
} rgb_word_t;
#endif

typedef struct
{
    uint16_t hue;
    uint8_t  sat;
    uint8_t  val;
} hsv_colour_t;

typedef hsv_colour_t hsv_word_t;

#endif

