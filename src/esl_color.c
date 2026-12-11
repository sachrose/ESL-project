#include <stddef.h>
#include "esl_color.h"
#include "esl_log.h"

#if ESTC_USB_CLI_ENABLED
static uint8_t max_value_3(uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t res = (a > b) ? a : b;
    return (res > c) ? res : c;
}

static uint8_t min_value_3(uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t res = (a < b) ? a : b;
    return (res < c) ? res : c;
}
#endif

bool is_color_diff(hsv_color_t current, hsv_color_t new)
{
    return (current.hue != new.hue) || (current.sat != new.sat) || (current.val != new.val);
}

void smooth_value_cycle(void* value_ptr,
                               bool is_uint16,
                               bool* phase_down,
                               uint16_t step,
                               uint16_t top_value)
{   
    if (value_ptr == NULL || phase_down == NULL)
    {
        esl_log_error("NULL pointer!");
        goto smooth_value_cycle_end;
    }
    
    uint32_t value = is_uint16 ? *(uint16_t*)value_ptr : *(uint8_t*)value_ptr;
    
    if (*phase_down)
    {
        *phase_down = (value > step);
        value = *phase_down ? (value - step) : MIN_COLOR_VALUE;
    }
    else
    {
        *phase_down = (value + step >= top_value);
        value = *phase_down ? top_value : (value + step);
    }

    if (is_uint16)
    {
        *(uint16_t*)value_ptr = (uint16_t)value;
    }
    else
    {
        *(uint8_t*)value_ptr = (uint8_t)value;
    }

smooth_value_cycle_end:
    return;
}

rgb_color_t hsv_to_rgb(hsv_color_t* hsv)
{    
    rgb_color_t out_color;
    uint32_t s, v;
    
    if (hsv->sat == MIN_COLOR_VALUE) 
    {
        out_color.red = out_color.green = out_color.blue = (uint8_t)(((uint32_t)hsv->val * MAX_RGB + 50) / 100);
        goto hsv_to_rgb_end;
    }

    uint16_t h = hsv->hue % 360;
    uint8_t region = h / 60;
    uint16_t remainder = (h % 60) * MAX_RGB / 60;

    s = ((uint32_t)hsv->sat * MAX_RGB + 50) / 100;
    v = ((uint32_t)hsv->val * MAX_RGB + 50) / 100;

    uint8_t p = (uint8_t)((v * (MAX_RGB - s) + MAX_RGB / 2) / MAX_RGB);
    uint8_t q = (uint8_t)((v * (MAX_RGB - ((s * remainder + MAX_RGB / 2) / MAX_RGB)) + MAX_RGB / 2) / MAX_RGB);
    uint8_t t = (uint8_t)((v * (MAX_RGB - ((s * (MAX_RGB - remainder) + MAX_RGB / 2) / MAX_RGB)) + MAX_RGB / 2) / MAX_RGB);

    switch (region)
    {
        case 0:  
            out_color.red = v; out_color.green = t; out_color.blue = p;
            break;
        case 1:
            out_color.red = q; out_color.green = v; out_color.blue = p;
            break;
        case 2:
            out_color.red = p; out_color.green = v; out_color.blue = t;
            break;
        case 3:
            out_color.red = p; out_color.green = q; out_color.blue = v;
            break;
        case 4:
            out_color.red = t; out_color.green = p; out_color.blue = v;
            break;
        default:
            out_color.red = v; out_color.green = p; out_color.blue = q;
            break;
    }

hsv_to_rgb_end:
    return out_color;
}

#if ESTC_USB_CLI_ENABLED
hsv_color_t rgb_to_hsv(rgb_color_t* rgb)
{
    hsv_color_t out_color;
    int32_t hue = MIN_COLOR_VALUE;
    int32_t max_val = (int32_t)(max_value_3(rgb->red, rgb->green, rgb->blue));
    int32_t min_val = (int32_t)(min_value_3(rgb->red, rgb->green, rgb->blue));
    int32_t delta = max_val - min_val;

    out_color.val = (uint8_t)((max_val * 100 + MAX_RGB / 2) / MAX_RGB);

    if (max_val == MIN_COLOR_VALUE || delta == MIN_COLOR_VALUE)
    {
        out_color.sat = MIN_COLOR_VALUE;
        out_color.hue = MIN_COLOR_VALUE;
        goto rgb_to_hsv_end;
    }

   out_color.sat = (uint8_t)((delta * 100 + max_val / 2) / max_val);

    if (max_val == rgb->red)
    {
        hue = (60 * (rgb->green - rgb->blue)) / delta;
        if (hue < MIN_COLOR_VALUE)
        {
            hue += 360;
        }
    }
    else if (max_val == rgb->green)
    {
        hue = 120 + (60 * (rgb->blue - rgb->red)) / delta;
    }
    else
    {
        hue = 240 + (60 * (rgb->red - rgb->green)) / delta;
    }

    out_color.hue = (uint16_t)hue;

rgb_to_hsv_end:
    return out_color;
}
#endif
