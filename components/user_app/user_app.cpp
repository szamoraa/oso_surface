#include <stdio.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "i2c_bsp.h"
#include "lcd_touch_bsp.h"
#include "driver/gpio.h"
#include "user_config.h"
#include "esp_log.h"
#include "user_app.h"
#include "lvgl_port_bsp.h"
#include "lvgl.h"

I2cMasterBus i2c_dev(ESP32_SCL_NUM, ESP32_SDA_NUM, 0);
LcdTouchPanel touch_dev(i2c_dev, TOUCH_ADDR);

LcdTouchPanel Custom_GetLcdTouchPanel(void) {
    return touch_dev;
}

void user_app_init(void) {}

// ─── Watch face state ────────────────────────────────────────────────────────

static lv_obj_t *time_label = NULL;
static lv_obj_t *secs_label = NULL;

// ─── Clock update (fires every 1 s) ─────────────────────────────────────────

static void clock_tick(lv_timer_t *) {
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);

    char hhmm[8], ss[4];
    snprintf(hhmm, sizeof(hhmm), "%02d:%02d", t.tm_hour, t.tm_min);
    snprintf(ss,   sizeof(ss),   "%02d",       t.tm_sec);

    lv_label_set_text(time_label, hhmm);
    lv_label_set_text(secs_label, ss);
}

// ─── UI init (called once inside lvgl_lock) ──────────────────────────────────

void user_ui_init(void) {
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

    // HH:MM — large, white, slightly above center
    time_label = lv_label_create(scr);
    lv_obj_set_style_text_font(time_label, &lv_font_montserrat_48, LV_PART_MAIN);
    lv_obj_set_style_text_color(time_label, lv_color_white(), LV_PART_MAIN);
    lv_label_set_text(time_label, "00:00");
    lv_obj_align(time_label, LV_ALIGN_CENTER, 0, -20);

    // SS — small, muted, below
    secs_label = lv_label_create(scr);
    lv_obj_set_style_text_font(secs_label, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(secs_label, lv_color_hex(0x555555), LV_PART_MAIN);
    lv_label_set_text(secs_label, "00");
    lv_obj_align(secs_label, LV_ALIGN_CENTER, 0, 42);

    clock_tick(NULL);
    lv_timer_create(clock_tick, 1000, NULL);
}
