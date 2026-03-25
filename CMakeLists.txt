cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(bme280_esp_at)

target_sources(app PRIVATE
  src/main.c
  src/esp.c
  src/bme280.c
  src/buffer.c
)

# Make headers in src/ visible
target_include_directories(app PRIVATE src)