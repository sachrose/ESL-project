#include <string.h>
#include "esl_log.h"
#include "esl_nvm.h"
#include "nrfx_nvmc.h"

static rw_info_t rw_info_get(bool is_one_word);
static bool is_word_empty(hsv_word_t* word);
static bool is_word_valid(hsv_word_t* word);
static void erase_pages(uint32_t start_addr, uint32_t page_count);
static void erase_handler(rw_info_t* info);
static bool esl_writable_check(uint32_t addr_to_write, uint32_t* words_to_write, uint32_t words_count);

#if ESTC_USB_CLI_ENABLED
static bool is_data_empty(color_data_t* data);
static bool is_data_valid(color_data_t* data);

//Clear the cache before loading from nvm
static void cache_init(void* data);

//Updating or adding color to the cache
static void data_apply_to_cache(color_data_t* nvm_data);

//Restore data after it has been erased from the page
static void data_restore_from_cache(rw_info_t* info);
#endif

static uint32_t manual_color_addr_write = MANUAL_COLOR_START_ADDR;
static hsv_word_t* last_word = NULL;

#if ESTC_USB_CLI_ENABLED
static uint32_t cli_color_addr_write = CLI_COLOR_START_ADDR;
static color_data_t* cache_ptr = NULL;
#endif

static rw_info_t rw_info_get(bool is_one_word)
{
    if (is_one_word)
    {
        return (rw_info_t)
        {
            .addr_to_write = &manual_color_addr_write,
            .start_addr    = MANUAL_COLOR_START_ADDR,
            .end_addr      = MANUAL_COLOR_END_ADDR,
            .words_count   = MANUAL_COLOR_WORD_COUNT,
            .page_count    = MANUAL_COLOR_PAGE_COUNT
        };
    }
    else
    {
#if ESTC_USB_CLI_ENABLED
        return (rw_info_t)
        {
            .addr_to_write = &cli_color_addr_write,
            .start_addr    = CLI_COLOR_START_ADDR,
            .end_addr      = CLI_COLOR_END_ADDR,
            .words_count   = CLI_COLOR_WORD_COUNT,
            .page_count    = CLI_COLOR_PAGE_COUNT
        };
#else
        return (rw_info_t) {0};
#endif
    }
}

static bool is_word_empty(hsv_word_t* word)
{
    return (word->hue == UINT16_MAX && word->sat == UINT8_MAX && word->val == UINT8_MAX);
}

static bool is_word_valid(hsv_word_t* word)
{
    return (word->hue <= MAX_HUE && word->sat <= MAX_SAT && word->val <= MAX_VAL);
}

static void erase_pages(uint32_t start_addr, uint32_t page_count)
{
    for (uint32_t i = 0; i < page_count; i++)
    {
        uint32_t page_addr = start_addr + (i * APP_DATA_PAGE_SIZE);
        nrfx_nvmc_page_erase(page_addr);
    }
}

static void erase_handler(rw_info_t* info)
{
    if ((info->start_addr < APP_DATA_START_ADDR) || 
        ((info->start_addr + info->page_count * APP_DATA_PAGE_SIZE) > APP_DATA_END_ADDR) ||
        (info->start_addr % APP_DATA_PAGE_SIZE != 0) ||
        (info->addr_to_write == NULL))
    {
        esl_log_error("Invalid flash erase range!");
        goto erase_handler_end;
    }
    
    esl_log_info("Page is full. Erasing...");
    erase_pages(info->start_addr, info->page_count);

    *info->addr_to_write = info->start_addr;
    
erase_handler_end:
    return;
}

#if ESTC_USB_CLI_ENABLED
static bool is_data_empty(color_data_t* data)
{
    return (data->type == EMPTY_DATA);
}

static bool is_data_valid(color_data_t* data)
{
    return (data->type == NAMED_DATA || data->type == DELETED_DATA);
}

static void cache_init(void* data)
{
    cache_ptr = (color_data_t*)data;
    memset(cache_ptr, EMPTY_DATA, sizeof(color_data_t) * USER_COLOR_COUNT);
}

static void data_apply_to_cache(color_data_t* nvm_data)
{
    if (nvm_data == NULL)
    {
        goto data_apply_to_cache_end;
    }

    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (cache_ptr[i].type == NAMED_DATA &&
            strncmp(cache_ptr[i].name, nvm_data->name, USER_NAME_LEN) == 0)
        {
            cache_ptr[i] = *nvm_data; 
            goto data_apply_to_cache_end;
        }
    }

    if (nvm_data->type == NAMED_DATA)
    {
        for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
        {
            if (cache_ptr[i].type == EMPTY_DATA || cache_ptr[i].type == DELETED_DATA)
            {
                cache_ptr[i] = *nvm_data;
                goto data_apply_to_cache_end;
            }
        }
    }
    
data_apply_to_cache_end:
    return;
}

static void data_restore_from_cache(rw_info_t* info)
{
    if (cache_ptr == NULL || info == NULL)
    {
        goto data_restore_from_cache_end;
    }

    uint32_t words_to_write[MAX_COLOR_WORD_COUNT];
    uint32_t step_bytes = info->words_count * APP_DATA_WORD_SIZE;

    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (cache_ptr[i].type == NAMED_DATA)
        {
            memcpy(words_to_write, &cache_ptr[i], step_bytes);

            if (!esl_writable_check(*info->addr_to_write, words_to_write, info->words_count))
            {
                esl_log_error("Writable check failed on cache restore!");
                goto data_restore_from_cache_end;
            }

            nrfx_nvmc_words_write(*info->addr_to_write, words_to_write, info->words_count);
            while (!nrfx_nvmc_write_done_check()) {}

            *info->addr_to_write += step_bytes;
        }
    }

data_restore_from_cache_end:
    return;
}

void cli_read_handler(color_data_t* cli_data)
{
    if (cli_data == NULL)
    {
        esl_log_error("NULL pointer!");
        goto cli_read_handler_end;
    }

    rw_info_t read_info = rw_info_get(false);
    cache_init(cli_data);

    for (uint32_t addr = CLI_COLOR_START_ADDR; addr < CLI_COLOR_END_ADDR; addr += sizeof(color_data_t))
    {
        color_data_t* current_data = (color_data_t*)addr;

        if (is_data_empty(current_data))
        {
            cli_color_addr_write = addr;
            break;
        }
        else if (is_data_valid(current_data))
        {
            data_apply_to_cache(current_data);
            cli_color_addr_write = addr + sizeof(color_data_t);
        }
        else
        {
            erase_handler(&read_info);
            break;
        }
    }

    if (cli_color_addr_write >= CLI_COLOR_END_ADDR)
    {
        erase_handler(&read_info);
        data_restore_from_cache(&read_info);
    }

cli_read_handler_end:
    return;
}
#endif

void manual_read_handler(hsv_word_t* hsv_word)
{    
    if (hsv_word == NULL)
    {
        esl_log_error("NULL pointer!");
        goto state_read_handler_end;
    }

    rw_info_t read_info = rw_info_get(true);
        
    for (uint32_t addr = MANUAL_COLOR_START_ADDR; addr < MANUAL_COLOR_END_ADDR; addr += APP_DATA_WORD_SIZE)
    {        
        hsv_word_t* current_addr = (hsv_word_t*)addr;

        if (is_word_empty(current_addr))
        {
            manual_color_addr_write = addr;
            break;
        }
        else if (is_word_valid(current_addr))
        {
            last_word = current_addr;
            continue;
        }
        else
        {
            erase_handler(&read_info);;
            last_word = NULL;
            break;
        }
    }

    if (last_word != NULL)
    {
        *hsv_word = *last_word;
        esl_log_info("HUE was loaded from nvm");
    }

state_read_handler_end:
    return;
}

static bool esl_writable_check(uint32_t addr_to_write, uint32_t* words_to_write, uint32_t words_count)
{
    bool result = true;

    if (words_to_write == NULL)
    {
        goto esl_writable_check_end;
    }
    
    for (uint32_t i = 0; i < words_count; i++)
    {
        uint32_t check_addr = addr_to_write + (i * APP_DATA_WORD_SIZE);
        if (!nrfx_nvmc_word_writable_check(check_addr, words_to_write[i]))
        {
            result = false;
            esl_log_error("Writable check failed");
            goto esl_writable_check_end;
        }
    }  

esl_writable_check_end:
    return result;
}

void write_handler(void* data, bool is_one_word)
{   
    if (data == NULL)
    {
        esl_log_error("NULL pointer!");
        goto write_handler_end;
    }
    
    rw_info_t write_info = rw_info_get(is_one_word);
    if (write_info.addr_to_write == NULL)
    {
        esl_log_error("NULL pointer!");
        goto write_handler_end;
    }

    uint32_t step_bytes = write_info.words_count * APP_DATA_WORD_SIZE;
    uint32_t words_to_write[MAX_COLOR_WORD_COUNT];
    memcpy(words_to_write, data, step_bytes);

    if (!esl_writable_check(*write_info.addr_to_write, words_to_write, write_info.words_count))
    {
        esl_log_error("Writable check failed!");
        goto write_handler_end;
    }

    nrfx_nvmc_words_write(*write_info.addr_to_write, words_to_write, write_info.words_count);
    while (!nrfx_nvmc_write_done_check()) {}

    *write_info.addr_to_write += step_bytes;

    if (*write_info.addr_to_write >= write_info.end_addr)
    {
        erase_handler(&write_info);
        
#if ESTC_USB_CLI_ENABLED
        if (is_one_word == false && cache_ptr != NULL)
        {
            data_restore_from_cache(&write_info);
        }
#endif
    }

write_handler_end:
    return;
}