#ifndef ESL_EEPROM_H
#define ESL_EEPROM_H

#include "esl_types.h"

#define BOOTLOADER_START_ADDR   0xE0000
#define APP_DATA_PAGE_COUNT     3
#define APP_DATA_PAGE_WORDS     1024
#define APP_DATA_PAGE_SIZE      (APP_DATA_PAGE_WORDS * sizeof(uint32_t))            // 4096
#define APP_DATA_AREA_SIZE      ((APP_DATA_PAGE_SIZE) * (APP_DATA_PAGE_COUNT))      // 12288 (0x3000)
#define APP_DATA_START_ADDR     ((BOOTLOADER_START_ADDR) - (APP_DATA_AREA_SIZE))    // 0xDD000
#define APP_DATA_END_ADDR       ((APP_DATA_START_ADDR) + (APP_DATA_AREA_SIZE))      // 0xE0000 (BOOTLOADER_START_ADDR)

#if ESTC_USB_CLI_ENABLED
typedef enum
{
    EMPTY       = 0xFF,
    CURRENT_HSV = 0x01,
    USER_HSV    = 0x02,
    USER_RGB    = 0x03,
    DELETED     = 0x00
} record_type_t;

typedef union
{
    hsv_word_t hsv;
    rgb_word_t rgb;
} colour_word_t;

typedef struct
{
    uint8_t       type;                // 1B
    colour_word_t color;               // 4B
    char          name[USER_NAME_LEN]; // 11B
} record_packed_t;
#endif

void state_read_handler(hsv_word_t* hsv_word);

void state_write_handler(hsv_word_t hsv_word);

#endif