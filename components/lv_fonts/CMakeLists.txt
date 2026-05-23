idf_component_register(
  SRCS "geist_thin_56.c"
  REQUIRES lvgl__lvgl
  INCLUDE_DIRS ".")

target_compile_definitions(${COMPONENT_LIB} PRIVATE LV_LVGL_H_INCLUDE_SIMPLE)
