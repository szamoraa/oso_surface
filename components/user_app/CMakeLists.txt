idf_component_register(
  SRCS "user_app.cpp"
  PRIV_REQUIRES main lvgl_port_bsp i2c_bsp driver esp_driver_gpio lv_fonts
  REQUIRES lcd_touch_bsp
  INCLUDE_DIRS "./")

if(CONFIG_OSO_WIFI_SYNC)
  target_link_libraries(${COMPONENT_LIB} PRIVATE
    idf::esp_wifi idf::nvs_flash idf::esp_event idf::esp_netif idf::lwip)
endif()
