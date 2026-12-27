.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error Please set DEVKITPRO to your devkitPro installation)
endif

TARGET := ldoe-switch-probe
BUILD := build
SOURCES := source
DATA :=
INCLUDES :=
NO_ICON := 1
APP_TITLE := LDoE compatibility probe
APP_AUTHOR := LDoE Switch Port
APP_VERSION := 0.1.0

include $(DEVKITPRO)/libnx/switch_rules
