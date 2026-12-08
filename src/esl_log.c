#include "esl_log.h"
#include "nrf_log_ctrl.h"
#include "nrf_log_backend_usb.h"
#include "nrf_log_default_backends.h"

void log_init(void)
{
    ret_code_t ret = NRF_LOG_INIT(NULL);
    APP_ERROR_CHECK(ret);

    NRF_LOG_DEFAULT_BACKENDS_INIT();
}

void esl_log_process(void)
{
    LOG_BACKEND_USB_PROCESS();
    NRF_LOG_PROCESS();
}

void esl_log_info(char* string)
{
    ESL_LOG_INFO("%s", string);
    __SEV();
}

void esl_log_error(char* string)
{
    ESL_LOG_ERROR("%s", string);
    __SEV();
}

void esl_log_color_hsv(char* event, hsv_color_t* color)
{
    ESL_LOG_INFO("%s %s [%d %d %d]", event, "HSV: ", color->hue, color->sat, color->val);
    __SEV();
}

void esl_log_color_rgb(char* event, rgb_color_t* color)
{
    ESL_LOG_INFO("%s %s [%d %d %d]", event, "RGB: ", color->red, color->green, color->blue);
    __SEV();
}
