#ifndef ESL_NWM_H
#define ESL_NWM_H

#include "esl_types.h"

#define BOOTLOADER_START_ADDR   0xE0000
#define APP_DATA_PAGE_COUNT     3
#define APP_DATA_PAGE_WORDS     1024
#define APP_DATA_WORD_SIZE      sizeof(uint32_t)
#define APP_DATA_PAGE_SIZE      (APP_DATA_PAGE_WORDS * APP_DATA_WORD_SIZE)          // 4096
#define APP_DATA_AREA_SIZE      ((APP_DATA_PAGE_SIZE) * (APP_DATA_PAGE_COUNT))      // 12288 (0x3000)
#define APP_DATA_START_ADDR     ((BOOTLOADER_START_ADDR) - (APP_DATA_AREA_SIZE))    // 0xDD000
#define APP_DATA_END_ADDR       ((APP_DATA_START_ADDR) + (APP_DATA_AREA_SIZE))      // 0xE0000 (BOOTLOADER_START_ADDR)

#define MANUAL_COLOR_WORD_COUNT     1
#define MANUAL_COLOR_PAGE_COUNT     1
#define MANUAL_COLOR_START_ADDR     APP_DATA_START_ADDR                             // 0xDD000
#define MANUAL_COLOR_END_ADDR       (MANUAL_COLOR_START_ADDR + APP_DATA_PAGE_SIZE)  // 0xDE000


#if ESTC_USB_CLI_ENABLED
#define CLI_COLOR_WORD_COUNT    4
#define CLI_COLOR_PAGE_COUNT    2
#define CLI_COLOR_START_ADDR    MANUAL_COLOR_END_ADDR // 0xDE000
#define CLI_COLOR_END_ADDR      APP_DATA_END_ADDR     // 0xE0000

#define MAX_COLOR_WORD_COUNT    CLI_COLOR_WORD_COUNT

#else
#define MAX_COLOR_WORD_COUNT    MANUAL_COLOR_WORD_COUNT
#endif

typedef struct
{
    uint32_t* addr_to_write;
    uint32_t start_addr;
    uint32_t end_addr;
    uint32_t words_count;
    uint32_t page_count;
} rw_info_t;

//Turns on the RGB-led with the last saved color
void manual_read_handler(hsv_word_t* hsv_word);

void write_handler(void* data, bool is_one_word);

#if ESTC_USB_CLI_ENABLED
//Fills the cache from nvm when the device is turned on
void cli_read_handler(color_data_t* data);
#endif

#endif