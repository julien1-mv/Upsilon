# Calculatrice IA : carte ESP32-S3 sur mesure (écran ST7789V 320x240, clavier TCA8418)
# Upsilon est compilé en bibliothèque statique (libepsilon.a) ; le projet ESP-IDF
# (esp32/) fournit app_main et les pilotes matériels (hal_*), puis fait l'édition de liens.
TOOLCHAIN = xtensa-esp32s3
EXE = a

EPSILON_TELEMETRY ?= 0
EPSILON_GETOPT = 0
USE_LIBA = 0
POINCARE_TREE_LOG = 0

SFLAGS := $(filter-out -fPIE, $(SFLAGS))
SFLAGS += -DESP32_CALC -mlongcalls -ffunction-sections -fdata-sections -fstrict-volatile-bitfields
SFLAGS += -DMICROPY_NLR_SETJMP=1
