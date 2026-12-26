# Cible ESP32-S3 (calculatrice IA) — sur le modèle du portage fxcg
ion_src += $(addprefix ion/src/simulator/esp32/, \
  main.cpp \
  clipboard.cpp \
  display.cpp \
  framebuffer.cpp \
  telemetry_init.cpp \
  keyboard.cpp \
  events_keyboard.cpp \
  events.cpp \
  timing.cpp \
  console.cpp \
  backlight.cpp \
  power.cpp \
  battery.cpp \
  usb.cpp \
  rtc.cpp \
)

liba_src += $(addprefix liba/src/, \
  strlcat.c \
  strlcpy.c \
)

ion_src += ion/src/shared/collect_registers.cpp

esp32_removed += $(addprefix ion/src/simulator/shared/, \
  main.cpp clipboard.cpp display.cpp framebuffer.cpp keyboard.cpp events_keyboard.cpp \
  events_platform.cpp events.cpp layout.cpp actions.cpp window.cpp timing.cpp console.cpp rtc.cpp \
)
esp32_removed += $(addprefix ion/src/shared/dummy/, backlight.cpp power.cpp battery.cpp usb.cpp)

ion_src := $(filter-out $(esp32_removed),$(ion_src))
SFLAGS := $(filter-out -Iion/src/simulator/external/sdl/include,$(SFLAGS))
