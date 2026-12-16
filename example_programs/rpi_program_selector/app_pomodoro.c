#include "app_pomodoro.h"

#include <stdio.h>

#include "buttons.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"

#include "lcd1602.h"
#include "rgb_led.h"

// Buttons
#define SW_UP 2
#define SW_DOWN 3
#define SW_LEFT 4
#define SW_RIGHT 5

// Joystick
#define JS_BUTTON 18
#define JS_X_PIN 26
#define JS_Y_PIN 27
#define JS_X_ADC 0
#define JS_Y_ADC 1

// Other hardware
#define BUZZER 19

#define RGB_R_PIN 20
#define RGB_G_PIN 21
#define RGB_B_PIN 22

static bool joystick_up(void) {
  adc_select_input(JS_Y_ADC);
  if (adc_read() > 3800)
    return true;
  return false;
}

static bool joystick_down(void) {
  adc_select_input(JS_Y_ADC);
  if (adc_read() < 250)
    return true;
  return false;
}

char *seconds_to_minuteseconds(int time_in_seconds, char *out,
                               size_t out_size) {
  int minutes = time_in_seconds / 60;
  int seconds = time_in_seconds % 60;

  snprintf(out, out_size, "%02d:%02d", minutes, seconds);
  return out;
}

static void init_dpad(void) {
  const uint pins[] = {SW_UP, SW_DOWN, SW_LEFT, SW_RIGHT};

  for (int i = 0; i < 4; i++) {
    gpio_init(pins[i]);
    gpio_set_dir(pins[i], GPIO_IN);
    gpio_pull_up(pins[i]);
  }
}

static void init_joystick(void) {
  adc_init();
  adc_gpio_init(JS_X_PIN);
  adc_gpio_init(JS_Y_PIN);

  gpio_init(JS_BUTTON);
  gpio_set_dir(JS_BUTTON, GPIO_IN);
  gpio_pull_up(JS_BUTTON);
}

static void init_buzzer(void) {
  gpio_init(BUZZER);
  gpio_set_dir(BUZZER, GPIO_OUT);
  gpio_put(BUZZER, 0);
}

static void init_rgb_gpio(void) {
  gpio_init(RGB_R_PIN);
  gpio_init(RGB_G_PIN);
  gpio_init(RGB_B_PIN);

  gpio_set_dir(RGB_R_PIN, GPIO_OUT);
  gpio_set_dir(RGB_G_PIN, GPIO_OUT);
  gpio_set_dir(RGB_B_PIN, GPIO_OUT);

  gpio_put(RGB_R_PIN, 0);
  gpio_put(RGB_G_PIN, 0);
  gpio_put(RGB_B_PIN, 0);
}

static void update_display(int minutes, int seconds) {
  char out[8];
  int time_in_seconds = minutes * 60 + seconds;
  seconds_to_minuteseconds(time_in_seconds, out, sizeof(out));

  lcd_gotoxy(1, 0);
  lcd_puts(out);
}

static int select_time(int minutes, int seconds) {
  int var = 1;
  while (1) {
    switch (var) {
    case 1:
      if (button_left_pressed()) {
        var = 3;
        continue;
      }
      if (button_right_pressed()) {
        var = 2;
        continue;
      } else if (button_up_pressed() || joystick_up()) {
        if (++minutes > 99)
          minutes = 0;
      } else if (button_down_pressed() || joystick_down()) {
        if (--minutes < 0)
          minutes = 99;
      }
      break;
    case 2:
      if (button_left_pressed()) {
        var = 1;
        continue;
      } else if (button_right_pressed()) {
        return minutes * 60 + seconds;
      } else if (button_up_pressed() || joystick_up()) {
        if (++seconds > 59)
          seconds = 0;
      } else if (button_down_pressed() || joystick_down()) {
        if (--seconds < 0)
          seconds = 59;
      }
      break;
    case 3:
      return -1; // left on minutes field: abort back to menu
    }
    update_display(minutes, seconds);
    sleep_ms(120);
  }
}

static int select_study_time(void) {
  int minutes = 25;
  int seconds = 0;
  lcd_gotoxy(0, 0);
  lcd_puts("ENTER STUDY TIME");
  return select_time(minutes, seconds);
}

static int select_break_time(void) {
  int minutes = 5;
  int seconds = 0;
  lcd_gotoxy(0, 0);
  lcd_puts("ENTER BREAK TIME");
  return select_time(minutes, seconds);
}

static bool countdown(int total_seconds, const char *label, bool is_study) {
  lcd_clear();
  gpio_put(RGB_R_PIN, is_study ? 0 : 1);
  gpio_put(RGB_G_PIN, is_study ? 1 : 0);

  for (int t = total_seconds; t > 0; t--) {
    char time[8];
    seconds_to_minuteseconds(t, time, sizeof time);
    lcd_gotoxy(0, 0);
    lcd_puts(label);
    lcd_gotoxy(1, 0);
    lcd_puts(time);
    if (button_left_pressed()) {
      return false;
    }
    if (button_right_pressed() || !gpio_get(JS_BUTTON)) {
      break;
    }
    sleep_ms(1000);
  }

  for (int i = 0; i < 3; i++) {
    gpio_put(BUZZER, 1);
    sleep_ms(150);
    gpio_put(BUZZER, 0);
    sleep_ms(100);
  }
  return true;
}

static bool study_break(int *break_time) {
  return countdown(*break_time, "BREAK! PHONELESS", false);
}

static bool study(int *study_time) {
  return countdown(*study_time, "STUDYING... ", true);
}

static void pomodoro_input_init(void) {
  init_dpad();
  init_joystick();
  init_buzzer();
  init_rgb_gpio();
}

static void run(void) {
  int study_time = select_study_time();
  if (study_time < 0)
    return;
  int break_time = select_break_time();
  if (break_time < 0)
    return;
  int cycle = 1;
  char count[17];
  char total_time[17];

  while (1) {
    if (!study(&study_time))
      break;
    if (!study_break(&break_time))
      break;

    cycle++;
  }
  snprintf(count, sizeof(count), "CYCLES: %d", cycle);
  snprintf(total_time, sizeof(total_time), "TOTAL: %d min",
           (cycle * study_time) / 60);
  lcd_clear();
  lcd_gotoxy(0, 0);
  lcd_puts(count);
  lcd_gotoxy(1, 0);
  lcd_puts(total_time);
  while (1) {
    if (button_left_pressed())
      break;
  }
}

void app_pomodoro_start(void) {
  lcd_clear();
  sleep_ms(1000);

  pomodoro_input_init();

  run();
}
