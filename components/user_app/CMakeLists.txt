idf_component_register(
  SRCS "user_app.cpp"
  PRIV_REQUIRES main lvgl_port_bsp i2c_bsp driver esp_driver_gpio
               esp_wifi nvs_flash esp_event esp_netif lwip
  REQUIRES lcd_touch_bsp
  INCLUDE_DIRS "./")
