# Chaîne de compilation ESP32-S3 (installée par ESP-IDF)
XTENSA_BIN ?= /root/.espressif/tools/xtensa-esp-elf/esp-13.2.0_20240530/xtensa-esp-elf/bin
CC = $(XTENSA_BIN)/xtensa-esp32s3-elf-gcc
CXX = $(XTENSA_BIN)/xtensa-esp32s3-elf-g++
LD = $(XTENSA_BIN)/xtensa-esp32s3-elf-g++
AR = $(XTENSA_BIN)/xtensa-esp32s3-elf-ar
OBJCOPY = $(XTENSA_BIN)/xtensa-esp32s3-elf-objcopy
SIZE = $(XTENSA_BIN)/xtensa-esp32s3-elf-size
GDB = gdb
