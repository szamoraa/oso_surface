idf_component_register(
  SRCS "lcd_touch_bsp.cpp"
  REQUIRES esp_driver_gpio
  PRIV_REQUIRES i2c_bsp
  INCLUDE_DIRS "./")
