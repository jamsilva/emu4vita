TARGET = ChimeraSNES2

APP_NAME         := ChimeraSNES\ 2
APP_NAME_EXT     :=
APP_DIR_NAME     := chimerasnes2
CORE_FILE_NAME   := chimerasnes2

SFO_TITLE_NAME   := ChimeraSNES 2
SFO_TITLE_ID     := CHMRSNES2

CORE_SOFTWARE    := Nintendo\ -\ SNES\ /\ SFC

MAKEFILE_PATH      := $(abspath $(lastword $(MAKEFILE_LIST)))
MAKEFILE_DIR       := $(dir $(MAKEFILE_PATH))

APP_DIR            := $(patsubst %/,%, $(MAKEFILE_DIR))
FRONTEND_DIR       := $(APP_DIR)/../../frontend
CORE_DIR           := $(APP_DIR)/../../cores/$(CORE_FILE_NAME)
CORE_MAKEFILE_DIR  := $(CORE_DIR)
CORE_MAKEFILE_NAME := Makefile

WANT_DISPLAY_ROTATE :=
WANT_ARCHIVE_ROM    := 1

CORE_MAKE_ARGS :=

CORE_DEFINES := \
	-DCHIMERASNES2_BUILD \
	-DSFC_BUILD

include $(FRONTEND_DIR)/Makefile.common
