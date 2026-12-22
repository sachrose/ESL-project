
#include <string.h>
#include "esl_led_ctrl.h"
#include "esl_color.h"
#include "esl_cli.h"
#include "esl_cli_cmds.h"
#include "esl_nvm.h"

static void cmd_help(uint32_t argc, char** argv);
static void cmd_rgb(uint32_t argc, char** argv);
static void cmd_hsv(uint32_t argc, char** argv);
static void cmd_color(uint32_t argc, char** argv);

static void cmd_color_add_rgb(uint32_t argc, char** argv);
static void cmd_color_add_hsv(uint32_t argc, char** argv);
static void cmd_color_add_cur(uint32_t argc, char** argv);
static void cmd_color_apply(uint32_t argc, char** argv);
static void cmd_color_del(uint32_t argc, char** argv);
static void cmd_color_list(uint32_t argc, char** argv);
static void cmd_color_help(uint32_t argc, char** argv);

//Saves the color to a list in memory (4 words)
static void save_color(hsv_color_t color, char* name);
static bool parse_number(char* string, uint32_t min, uint32_t max, uint32_t* out_value);
static bool parse_color(char* const* numbers, bool is_rgb, void* out_ptr);
static void esl_cli_print_colour_values(char* format, uint16_t value_1, uint8_t value_2, uint8_t value_3);

static const cli_command_t commands_list[CMD_COUNT] = 
{
    {"RGB",   "RGB <red> <green> <blue> - the device sets current color to specified one. Use 'RGB' without specifying values to see the current ones.\r\n", cmd_rgb},
    {"HSV",   "HSV <hue> <saturation> <value> - the same with RGB, but color is specified in HSV.\r\n", cmd_hsv},
    {"color", "color - some func for color control. Use 'color --help' for flags.\r\n", cmd_color},
    {"help",  "help - print information about supported commands.\r\n", cmd_help}
};

static const cli_command_t cmd_color_flags_list[COLOR_ARGS] =
{
    {"-ar",    "color -ar <r> <g> <b> <color_name> - add rgb color to the list\r\n", cmd_color_add_rgb},
    {"-ah",    "color -ah <h> <s> <v> <color_name> - add hsv color to the list\r\n", cmd_color_add_hsv},
    {"-ac",    "color -ac <color_name> - add current color to the list\r\n", cmd_color_add_cur},
    {"-d",     "color -d <color_name> - delete color from the list\r\n", cmd_color_del},
    {"-a",     "color -a <color_name> - apply color\r\n", cmd_color_apply},
    {"-l",     "color -l - display the list of colors\r\n", cmd_color_list},
    {"--help", "color --help - display this help message\r\n", cmd_color_help},
};

static char* cli_errors_list[CLI_ERROR_COUNT] =
{
    [UNKNOWN] = "Error: Unknown command!\r\n",
    [RANGE_RGB] = "Error: R, G, B must be numbers in range 0..255\r\n",
    [RANGE_HSV] ="Error: H, S, V must be numbers in range 0..360, 0..100, 0..100\r\n",
    [OVERFLOW] = "Error: Input is too long.\r\n",
    [NO_EMPTY_SPACE] = "Error: No empty space\r\n",
    [NOT_FOUND] = "Error: color not found\r\n"
};

static user_color_t user_colors_cache[USER_COLOR_COUNT];

save_color_callback_t save_color_callback = NULL;

static void cmd_help(uint32_t argc, char** argv)
{
    if (argc != 1)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_help_handler_end;
    }

    esl_cli_print("\t\tSupported commands:\r\n");
    for (uint32_t i = 0; i < CMD_COUNT; i++)
    {
        esl_cli_print(commands_list[i].command_description);
    }

cmd_help_handler_end:
    return;
}

static void cmd_rgb(uint32_t argc, char** argv)
{
    rgb_color_t rgb;

    if (argc == 1)
    {
        rgb = current_rgb_request();
        esl_cli_print_colour_values("RGB", rgb.red, rgb.green, rgb.blue);
        goto cmd_rgb_end;
    }
    
    if (argc != HSV_RGB_ARGS)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_rgb_end;
    }

    if (PARSE_COLOR(&argv[1], &rgb))
    {
        rgb_set(&rgb);
    }
    else
    {
        esl_cli_print(cli_errors_list[RANGE_RGB]);
        goto cmd_rgb_end;
    }
    
cmd_rgb_end:
    return;
}

static void cmd_hsv(uint32_t argc, char** argv)
{
    hsv_color_t hsv;

    if (argc == 1)
    {
        hsv = current_hsv_request();
        esl_cli_print_colour_values("HSV", hsv.hue, hsv.sat, hsv.val);
        goto cmd_hsv_end;
    }

    if (argc != HSV_RGB_ARGS)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_hsv_end;
    }

    if (PARSE_COLOR(&argv[1], &hsv))
    {
        hsv_set(&hsv); 
    }
    else
    {
        esl_cli_print(cli_errors_list[RANGE_HSV]);
        goto cmd_hsv_end;
    }   

cmd_hsv_end:
    return;
}

static void cmd_color(uint32_t argc, char** argv)
{
    if (argc < 2)
    {
        cmd_color_help(argc - 1, &argv[1]);
        goto cmd_color_end;
    }

    for (uint32_t i = 0; i < COLOR_ARGS; i++)
    {
        if (strcmp(argv[1], cmd_color_flags_list[i].command_name) == 0)
        {
            cmd_color_flags_list[i].handler(argc - 1, &argv[1]);
            goto cmd_color_end;
        }
    }
    
    esl_cli_print(cli_errors_list[UNKNOWN]);
    
cmd_color_end:
    return;
}

static void cmd_color_add_rgb(uint32_t argc, char** argv)
{
    rgb_color_t rgb;
    hsv_color_t hsv;

    if (argc != 5)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_color_add_rgb_end;
    }
    
    if (PARSE_COLOR(&argv[1], &rgb))
    {
        hsv = rgb_to_hsv(&rgb);
        save_color(hsv, argv[argc - 1]);
    }
    else
    {
        esl_cli_print(cli_errors_list[RANGE_RGB]);
    }
    

cmd_color_add_rgb_end:
    return;
}

static void cmd_color_add_hsv(uint32_t argc, char** argv)
{
    hsv_color_t hsv;

    if (argc != 5)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_color_add_hsv_end;
    }
    
    if(PARSE_COLOR(&argv[1], &hsv))
    {
        save_color(hsv, argv[argc - 1]);
    }
    else
    {
        esl_cli_print(cli_errors_list[RANGE_HSV]);
    }    

cmd_color_add_hsv_end:
    return;
}

static void cmd_color_add_cur(uint32_t argc, char** argv)
{
    if (argc != 2)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_color_add_cur_end;
    }

    hsv_color_t hsv = current_hsv_request();
    save_color(hsv, argv[argc - 1]);

cmd_color_add_cur_end:
    return;
}

static void cmd_color_apply(uint32_t argc, char** argv)
{
    if (argc != 2)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_color_apply_end;
    }

    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (user_colors_cache[i].type == NAMED_DATA && strcmp(argv[argc - 1], user_colors_cache[i].name) == 0)
        {
            hsv_set(&user_colors_cache[i].color);
            if (save_color_callback != NULL)
            {
                save_color_callback(&user_colors_cache[i].color, true);
            }
            esl_cli_print("Color applied!\r\n");
            goto cmd_color_apply_end;
        }
    }

    esl_cli_print(cli_errors_list[NOT_FOUND]);

cmd_color_apply_end:
    return;
}

static void cmd_color_del(uint32_t argc, char** argv)
{
    if (argc != 2) {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_color_del_end;
    }
    
    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (user_colors_cache[i].type == NAMED_DATA && strcmp(argv[argc - 1], user_colors_cache[i].name) == 0)
        {
            user_colors_cache[i].type = DELETED_DATA;
            if (save_color_callback != NULL)
            {
                save_color_callback(&user_colors_cache[i], false);
            }
            memset(&user_colors_cache[i], EMPTY_DATA, sizeof(user_color_t));

            esl_cli_print("Color deleted!\r\n");
            goto cmd_color_del_end;
        }
    }
    esl_cli_print(cli_errors_list[NOT_FOUND]);

cmd_color_del_end:
    return;
}

static void cmd_color_list(uint32_t argc, char** argv)
{
    if (argc != 1) {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_color_list_end;
    }

    bool is_empty = true;

    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (user_colors_cache[i].type == NAMED_DATA)
        {
            esl_cli_print(user_colors_cache[i].name);
            esl_cli_print("\r\n");
            is_empty = false;
        }
    }

    if (is_empty)
    {
        esl_cli_print("Color list is empty.\r\n");
    }

cmd_color_list_end:
    return;
}

static void cmd_color_help(uint32_t argc, char** argv)
{
    if (argc > 2)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto cmd_color_help_end;
    }
    
    for (uint32_t i = 0; i < COLOR_ARGS; i++)
    {
        esl_cli_print(cmd_color_flags_list[i].command_description);
    }

cmd_color_help_end:
    return;    
}

static void save_color(hsv_color_t color, char* name)
{
    if (name == NULL)
    {
        esl_cli_print(cli_errors_list[UNKNOWN]);
        goto save_color_end;
    }

    if (strlen(name) >= USER_NAME_LEN)
    {
        esl_cli_print(cli_errors_list[OVERFLOW]);
        esl_cli_print("The name is at most 10 chars long!\r\n");
        goto save_color_end;
    }

    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (user_colors_cache[i].type == NAMED_DATA && strcmp(name, user_colors_cache[i].name) == 0)
        {
            esl_cli_print("Error: color with this name already exists!\r\n");
            goto save_color_end;
        }
    }
    
    for (uint32_t i = 0; i < USER_COLOR_COUNT; i++)
    {
        if (user_colors_cache[i].type == EMPTY_DATA || user_colors_cache[i].type == DELETED_DATA)
        {
            memset(&user_colors_cache[i], 0, sizeof(color_data_t));
            user_colors_cache[i].type = NAMED_DATA;
            user_colors_cache[i].color = color;
            strncpy(user_colors_cache[i].name, name, USER_NAME_LEN - 1);
            user_colors_cache[i].name[USER_NAME_LEN - 1] = '\0';

            if (save_color_callback != NULL)
            {
                save_color_callback(&user_colors_cache[i], false);
            }

            esl_cli_print("New color saved!\r\n");
            goto save_color_end;
        }
    }
    esl_cli_print(cli_errors_list[NO_EMPTY_SPACE]);

save_color_end:
    return;
}

static bool parse_number(char* string, uint32_t min, uint32_t max, uint32_t* out_value)
{
    bool result = false;
    
    if (string == NULL || string[0] == '\0' || min > max || out_value == NULL)
    {
        goto parse_number_end;
    }

    uint32_t value = 0;

    for (uint32_t i = 0; string[i] != '\0'; i++)
    {
        if (string[i] < '0' || string[i] > '9')
        {
            goto parse_number_end;
        }
        
        value = value * 10 + (uint32_t)(string[i] - '0');

        if (value > max)
        {
            goto parse_number_end;
        }      
    }

    if (value < min)
    {
        goto parse_number_end;
    }

    *out_value = value;
    result = true;

parse_number_end:
    return result;
}

static bool parse_color(char* const* numbers, bool is_rgb, void* out_ptr)
{
    bool result = false;

    if (numbers == NULL || out_ptr == NULL)
    {
        goto parse_color_end;
    }
       
    uint32_t buf[3];
    uint32_t max_0 = is_rgb ? MAX_RGB : MAX_HUE;
    uint32_t max_1 = is_rgb ? MAX_RGB : MAX_SAT;
    uint32_t max_2 = is_rgb ? MAX_RGB : MAX_VAL;

    if (parse_number(numbers[0], MIN_COLOR_VALUE, max_0, &buf[0]) &&
        parse_number(numbers[1], MIN_COLOR_VALUE, max_1, &buf[1]) &&
        parse_number(numbers[2], MIN_COLOR_VALUE, max_2, &buf[2]))
    {
        if (is_rgb)
        {
            rgb_color_t* rgb = (rgb_color_t*)out_ptr;
            rgb->red   = (uint8_t)buf[0];
            rgb->green = (uint8_t)buf[1];
            rgb->blue  = (uint8_t)buf[2];
        }
        else
        {
            hsv_color_t* hsv = (hsv_color_t*)out_ptr;
            hsv->hue = (uint16_t)buf[0];
            hsv->sat = (uint8_t)buf[1];
            hsv->val = (uint8_t)buf[2];
        }
        result = true;
    }

parse_color_end:
    return result;
}

static void esl_cli_print_colour_values(char* format, uint16_t value_1, uint8_t value_2, uint8_t value_3)
{
    static char output_buf[LINE_OUT_SIZE];

    uint32_t line = snprintf(output_buf, sizeof(output_buf), "%s: [%d %d %d]\r\n", format, value_1, value_2, value_3);
    
    if (line > 0)
    {
        esl_cli_print(output_buf);
    }
}

void esl_cli_cmds_init(save_color_callback_t save_color)
{
    save_color_callback = save_color;

    cli_read_handler(user_colors_cache);

    esl_cli_cmds_reg(commands_list, CMD_COUNT);
}
