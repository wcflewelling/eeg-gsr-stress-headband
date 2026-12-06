// BME 462 Lab 7 / Project 13 - LED output test (no sensing).
// Drives the onboard LED and GP15 (feedback LED/buzzer) on a fixed timer:
// ON for 2 s, OFF for 3 s, repeating every 5 s. It does not read the ADCs,
// so it checks the feedback output wiring only, not stress detection.
#include <stdio.h>
#include "pico/stdlib.h"

#define FEEDBACK_PIN 15
#define LED_PIN      PICO_DEFAULT_LED_PIN
#define PERIOD_MS    5000
#define ON_MS        2000

int main() {
    stdio_init_all();
    gpio_init(LED_PIN);      gpio_set_dir(LED_PIN, GPIO_OUT);
    gpio_init(FEEDBACK_PIN); gpio_set_dir(FEEDBACK_PIN, GPIO_OUT);
    for (uint32_t n = 0;; n++) {
        gpio_put(LED_PIN, 1); gpio_put(FEEDBACK_PIN, 1);
        printf("LED test: cycle %lu ON\n", (unsigned long)n);
        sleep_ms(ON_MS);
        gpio_put(LED_PIN, 0); gpio_put(FEEDBACK_PIN, 0);
        sleep_ms(PERIOD_MS - ON_MS);
    }
}
