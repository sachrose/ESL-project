#ifndef ESL_COLOR_H
#define ESL_COLOR_H

#include "esl_types.h"

#define ESL_STATUS_STEP_SLOW    20
#define ESL_STATUS_STEP_FAST    50
#define ESL_HSV_STEP            1

#define SMOOTH_VALUE_CYCLE(value_ptr, phase_ptr, step, top_value) \
        smooth_value_cycle((value_ptr), (sizeof(*(value_ptr)) == sizeof(uint16_t)), (phase_ptr), (step), (top_value))

typedef struct
{
    uint16_t value;
    uint16_t min;
    uint16_t max;
    uint16_t step;
    bool     phase_down;
} smooth_cycle_t;

bool is_color_diff(hsv_color_t current, hsv_color_t new);

void smooth_value_cycle(void* value_ptr, bool is_uint16, bool* phase_down, uint16_t step, uint16_t top_value);

rgb_color_t hsv_to_rgb(hsv_color_t* hsv);

#if ESTC_USB_CLI_ENABLED
hsv_color_t rgb_to_hsv(rgb_color_t* rgb);
#endif

#endif