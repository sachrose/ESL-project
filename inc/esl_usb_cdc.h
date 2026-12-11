#ifndef ESL_USB_CDC_H
#define ESL_USB_CDC_H

#include <stdbool.h>
#include <stdint.h>
#include "esl_types.h"

#define CDC_ACM_COMM_INTERFACE  2
#define CDC_ACM_COMM_EPIN       NRF_DRV_USBD_EPIN3
#define CDC_ACM_DATA_INTERFACE  3
#define CDC_ACM_DATA_EPIN       NRF_DRV_USBD_EPIN4
#define CDC_ACM_DATA_EPOUT      NRF_DRV_USBD_EPOUT4

typedef void (*esl_usb_cdc_evt_cb_t)(esl_usb_cdc_evt_t event, char rx_char);

typedef struct
{
    esl_usb_cdc_evt_cb_t event_cb;
    char rx_byte[READ_SIZE];
    volatile bool tx_done;
} usb_cdc_context_t;

void esl_usb_cdc_init(esl_usb_cdc_evt_cb_t evt_callback);

void esl_usb_cdc_write(const char* output);

void esl_usb_cdc_write_buf(const char* buf, uint32_t length);

#endif