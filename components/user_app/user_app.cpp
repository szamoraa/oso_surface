#include <stdio.h>
#include <time.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "nvs_flash.h"
#include "i2c_bsp.h"
#include "lcd_touch_bsp.h"
#include "driver/gpio.h"
#include "user_config.h"
#include "esp_log.h"
#include "user_app.h"
#include "lvgl_port_bsp.h"
#include "lvgl.h"

static const char *TAG = "oso";

// ─── Touch ───────────────────────────────────────────────────────────────────

I2cMasterBus i2c_dev(ESP32_SCL_NUM, ESP32_SDA_NUM, 0);
LcdTouchPanel touch_dev(i2c_dev, TOUCH_ADDR);

LcdTouchPanel Custom_GetLcdTouchPanel(void) { return touch_dev; }

// ─── WiFi + SNTP ─────────────────────────────────────────────────────────────

static EventGroupHandle_t s_wifi_eg;
#define WIFI_CONNECTED BIT0
#define WIFI_FAILED    BIT1
static int s_retry;

static void wifi_handler(void *, esp_event_base_t base, int32_t id, void *) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (++s_retry < 10) esp_wifi_connect();
        else xEventGroupSetBits(s_wifi_eg, WIFI_FAILED);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_retry = 0;
        xEventGroupSetBits(s_wifi_eg, WIFI_CONNECTED);
    }
}

static void wifi_init(void) {
    s_wifi_eg = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,    wifi_handler, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT,   IP_EVENT_STA_GOT_IP, wifi_handler, NULL, NULL);

    wifi_config_t wc = {};
    strlcpy((char *)wc.sta.ssid,     CONFIG_WIFI_SSID, sizeof(wc.sta.ssid));
    strlcpy((char *)wc.sta.password, CONFIG_WIFI_PASS, sizeof(wc.sta.password));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());

    EventBits_t bits = xEventGroupWaitBits(s_wifi_eg, WIFI_CONNECTED | WIFI_FAILED,
                                           pdFALSE, pdFALSE, pdMS_TO_TICKS(15000));
    if (bits & WIFI_CONNECTED) {
        ESP_LOGI(TAG, "WiFi connected");
    } else {
        ESP_LOGW(TAG, "WiFi failed — running without SNTP");
    }
}

static void sntp_sync(void) {
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();

    time_t now = 0;
    struct tm t = {};
    for (int i = 0; i < 20 && t.tm_year < (2024 - 1900); i++) {
        ESP_LOGI(TAG, "Waiting for SNTP sync...");
        vTaskDelay(pdMS_TO_TICKS(2000));
        time(&now);
        localtime_r(&now, &t);
    }
    // Set your local timezone here, e.g. "CST6CDT" or "EST5EDT"
    setenv("TZ", CONFIG_SNTP_TIMEZONE, 1);
    tzset();
    ESP_LOGI(TAG, "Time synced");
}

// ─── Watch face ──────────────────────────────────────────────────────────────

// 466×466 round AMOLED — center at (233,233)
#define CX       233
#define CY       233
#define ORBIT_R  215   // sits ~18px inside the 233-radius edge
#define DOT_D    18

// Colors from Figma design
#define COL_H  0xff3b5d   // red
#define COL_M  0x698eff   // blue
#define COL_S  0x01ee95   // green
#define COL_BG 0x0f0e12   // near-black

static lv_obj_t *lbl_h, *lbl_m, *lbl_s;
static lv_obj_t *dot_h, *dot_m, *dot_s;

// angle_clock: 0 = 12 o'clock, clockwise in radians
static void place_dot(lv_obj_t *dot, float angle) {
    int x = (int)(CX + ORBIT_R * sinf(angle)) - DOT_D / 2;
    int y = (int)(CY - ORBIT_R * cosf(angle)) - DOT_D / 2;
    lv_obj_set_pos(dot, x, y);
}

static void clock_tick(lv_timer_t *) {
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);

    char buf[4];
    snprintf(buf, sizeof(buf), "%02d", t.tm_hour);  lv_label_set_text(lbl_h, buf);
    snprintf(buf, sizeof(buf), "%02d", t.tm_min);   lv_label_set_text(lbl_m, buf);
    snprintf(buf, sizeof(buf), "%02d", t.tm_sec);   lv_label_set_text(lbl_s, buf);

    // Hour hand sweeps full circle in 12 hours, offset by minutes
    float h_ang = ((t.tm_hour % 12) * 3600.0f + t.tm_min * 60.0f + t.tm_sec) / 43200.0f * 2.0f * (float)M_PI;
    // Minute hand sweeps full circle in 60 minutes, offset by seconds
    float m_ang = (t.tm_min * 60.0f + t.tm_sec) / 3600.0f * 2.0f * (float)M_PI;
    place_dot(dot_h, h_ang);
    place_dot(dot_m, m_ang);
}

static void sec_tick(lv_timer_t *) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    float s_frac = (ts.tv_sec % 60) + ts.tv_nsec / 1.0e9f;
    float s_ang  = s_frac / 60.0f * 2.0f * (float)M_PI;
    place_dot(dot_s, s_ang);
}

static lv_obj_t *make_dot(lv_obj_t *scr, uint32_t col_hex) {
    lv_obj_t *d = lv_obj_create(scr);
    lv_obj_set_size(d, DOT_D, DOT_D);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(d, lv_color_hex(col_hex), 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(d, 0, 0);
    lv_obj_set_style_pad_all(d, 0, 0);
    lv_obj_set_scrollbar_mode(d, LV_SCROLLBAR_MODE_OFF);
    return d;
}

static lv_obj_t *make_label(lv_obj_t *scr, uint32_t col_hex, int y_ofs) {
    lv_obj_t *l = lv_label_create(scr);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(col_hex), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(l, "00");
    lv_obj_align(l, LV_ALIGN_CENTER, 0, y_ofs);
    return l;
}

void user_ui_init(void) {
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    // Stacked H / M / S labels, centered, ~66px apart (fits comfortably on 466px)
    lbl_h = make_label(scr, COL_H, -66);
    lbl_m = make_label(scr, COL_M,   0);
    lbl_s = make_label(scr, COL_S, +66);

    // Orbiting edge dots
    dot_h = make_dot(scr, COL_H);
    dot_m = make_dot(scr, COL_M);
    dot_s = make_dot(scr, COL_S);

    clock_tick(NULL);
    sec_tick(NULL);
    lv_timer_create(clock_tick, 1000, NULL);   // update labels + hour/min dots every second
    lv_timer_create(sec_tick,     33, NULL);   // ~30 fps for smooth seconds sweep
}

// ─── App init (runs before LVGL, on main task) ───────────────────────────────

void user_app_init(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    wifi_init();
    sntp_sync();
}
