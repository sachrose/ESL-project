#ifndef ESL_CLI_CMDS_H
#define ESL_CLI_CMDS_H

#if ESTC_USB_CLI_ENABLED

#include "esl_types.h"

#define CMD_COUNT     4
#define LINE_OUT_SIZE 32

#define NO_ARGS       1
#define HSV_RGB_ARGS  4
#define COLOR_ARGS    7

#define PARSE_COLOR(string, out_ptr) _Generic((out_ptr),\
        rgb_color_t*: parse_color((string), true, (out_ptr)), \
        hsv_color_t*: parse_color((string), false, (out_ptr)))


void esl_cli_cmds_init(save_color_callback_t save_color);

#endif //ESTC_USB_CLI_ENABLED

#endif //ESL_CLI_CMDS_H