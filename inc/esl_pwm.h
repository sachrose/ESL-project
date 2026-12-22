#ifndef ESL_PWM_H
#define ESL_PWM_H

#include "nrf_gpio.h"
#include "esl_color.h"

#define LED1_G  NRF_GPIO_PIN_MAP(0,6)
#define LED2_R  NRF_GPIO_PIN_MAP(0,8)
#define LED2_G  NRF_GPIO_PIN_MAP(1,9)
#define LED2_B  NRF_GPIO_PIN_MAP(0,12)

void led_pwm_init(void);

void update_status_pwm(uint16_t duty);

void update_rgb_pwm(rgb_color_t rgb);

#endif
