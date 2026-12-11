#include <string.h>
#include "app_usbd.h"
#include "app_usbd_serial_num.h"
#include "app_usbd_cdc_acm.h"
#include "nordic_common.h"
#include "esl_usb_cdc.h"
#include "esl_log.h"

static void usb_ev_handler(app_usbd_class_inst_t const* p_inst, app_usbd_cdc_acm_user_event_t event);

APP_USBD_CDC_ACM_GLOBAL_DEF(usb_cdc_acm,
                            usb_ev_handler,
                            CDC_ACM_COMM_INTERFACE,
                            CDC_ACM_DATA_INTERFACE,
                            CDC_ACM_COMM_EPIN,
                            CDC_ACM_DATA_EPIN,
                            CDC_ACM_DATA_EPOUT,
                            APP_USBD_CDC_COMM_PROTOCOL_NONE);

usb_cdc_context_t usb_cdc_context = 
{
    .event_cb    = NULL,
    .tx_done     = true,
};

static void usb_ev_handler(app_usbd_class_inst_t const* p_inst, app_usbd_cdc_acm_user_event_t event)
{
    switch (event)
    {
        case APP_USBD_CDC_ACM_USER_EVT_PORT_OPEN:
        {
            usb_cdc_context.tx_done = true;
            app_usbd_cdc_acm_read(&usb_cdc_acm, usb_cdc_context.rx_byte, READ_SIZE);

            if (usb_cdc_context.event_cb != NULL)
            {
                usb_cdc_context.event_cb(PORT_OPEN, '\0');
            }
            break;
        }
        case APP_USBD_CDC_ACM_USER_EVT_PORT_CLOSE:
        {
            if (usb_cdc_context.event_cb != NULL)
            {
                usb_cdc_context.event_cb(PORT_CLOSE, '\0');
            }
            break;
        }
        case APP_USBD_CDC_ACM_USER_EVT_TX_DONE:
        {
            usb_cdc_context.tx_done = true;
            esl_log_info("TX done");
            break;
        }
        case APP_USBD_CDC_ACM_USER_EVT_RX_DONE:
        {
            ret_code_t ret;
            do
            {
                if (usb_cdc_context.event_cb != NULL)
                {
                    usb_cdc_context.event_cb(RX_CHAR, usb_cdc_context.rx_byte[0]);
                }
                
                ret = app_usbd_cdc_acm_read(&usb_cdc_acm, usb_cdc_context.rx_byte, READ_SIZE);
            } while (ret == NRF_SUCCESS);
            break;
        }
        default:
            break;
    }
}

void esl_usb_cdc_init(esl_usb_cdc_evt_cb_t evt_callback)
{
    usb_cdc_context.event_cb    = evt_callback;
    usb_cdc_context.tx_done     = true;

    app_usbd_class_inst_t const * class_cdc_acm = app_usbd_cdc_acm_class_inst_get(&usb_cdc_acm);
    app_usbd_class_append(class_cdc_acm);
}

void esl_usb_cdc_write_buf(const char* buf, uint32_t length)
{
    if ((buf == NULL) || (length == 0))
    {
        goto esl_usb_cdc_write_buf_end;
    }

    usb_cdc_context.tx_done = false;
    while (app_usbd_cdc_acm_write(&usb_cdc_acm, buf, length) == NRF_ERROR_BUSY)
    {
        while (app_usbd_event_queue_process())
        {
            /* Nothing to do */
        }
    }

esl_usb_cdc_write_buf_end:
    return;
}

void esl_usb_cdc_write(const char* output)
{
    if (output == NULL)
    {
        goto esl_usb_cdc_write_end;
    }

    esl_usb_cdc_write_buf(output, (uint32_t)strlen(output));

esl_usb_cdc_write_end:
    return;
}