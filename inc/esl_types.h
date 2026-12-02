#ifndef ESL_TYPES_H
#define ESL_TYPES_H

#include <stdint.h>

#define ESL_DEVICE_ID   {6, 6, 1, 3}

#define MAX_HUE         359
#define MAX_SAT         100
#define MAX_VAL         100
#define MAX_RGB         255
#define MIN_COLOR_VALUE 0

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

#endif