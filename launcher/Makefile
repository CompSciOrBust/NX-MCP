#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR ?= $(CURDIR)

PLATFORM ?= switch1

ifeq ($(PLATFORM),switch1)
include $(DEVKITPRO)/libnx/switch_rules
TARGET := launcher
BUILD := build
ROMFS := romfs
CPU := -march=armv8-a+crc+crypto -mtune=cortex-a57
GRAPHICS_LIBS := -lglfw3 -lEGL -lglapi -ldrm_nouveau
MODULE_FILE := exefs.nsp
else ifeq ($(PLATFORM),switch2)
include $(DEVKITPRO)/libounce/switch2_rules
TARGET := launcher-switch2
BUILD := build-switch2
ROMFS := $(BUILD)/romfs
CPU := $(SWITCH2_CPU)
GRAPHICS_LIBS := -lglfw3 -lEGL
MODULE_FILE := nx-mcp.nso
else
$(error Unsupported PLATFORM "$(PLATFORM)"; use switch1 or switch2)
endif

#---------------------------------------------------------------------------------
ARRIBA_DIR	:=	../vendor/Arriba
SERVER_DIR	:=	../server

SOURCES		:=	source ../common \
				$(ARRIBA_DIR)/source \
				$(ARRIBA_DIR)/source/input \
				$(ARRIBA_DIR)/source/font \
				$(ARRIBA_DIR)/source/primitives \
				$(ARRIBA_DIR)/source/elements
DATA		:=	data
INCLUDES	:=	../common ../vendor/json/single_include \
				$(ARRIBA_DIR)/include \
				$(ARRIBA_DIR)/include/elements \
				$(ARRIBA_DIR)/include/font \
				$(ARRIBA_DIR)/include/input \
				$(ARRIBA_DIR)/include/primitives
APP_TITLE	:=	NX-MCP Launcher
APP_AUTHOR	:=	CompSciOrBust
APP_VERSION	:=	1.1.0

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	$(CPU) -mtp=soft -fPIE

# Prefer the platform-specific pkg-config wrapper. Fall back to the host
# executable with its search path restricted to the selected target libraries.
ifeq ($(PLATFORM),switch2)
FREETYPE_PKG_CONFIG := $(PORTLIBS_SWITCH2)/bin/aarch64-none-elf-pkg-config
TARGET_PKG_CONFIG_LIBDIR := $(PORTLIBS_SWITCH2)/lib/pkgconfig:$(PORTLIBS)/lib/pkgconfig
else
FREETYPE_PKG_CONFIG := $(PORTLIBS)/bin/aarch64-none-elf-pkg-config
TARGET_PKG_CONFIG_LIBDIR := $(PORTLIBS)/lib/pkgconfig
endif

ifeq ($(wildcard $(FREETYPE_PKG_CONFIG)),)
FREETYPE_PKG_CONFIG := env PKG_CONFIG_DIR= PKG_CONFIG_PATH= PKG_CONFIG_SYSROOT_DIR= PKG_CONFIG_LIBDIR="$(TARGET_PKG_CONFIG_LIBDIR)" pkg-config --static
endif

CFLAGS	:=	-g -Wall -O2 -ffunction-sections \
			$(ARCH) $(DEFINES)

CFLAGS	+=	$(INCLUDE) -D__SWITCH__

CXXFLAGS	:=	$(CFLAGS) -fno-rtti -fno-exceptions `$(FREETYPE_PKG_CONFIG) --cflags freetype2`

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=$(LIBNX)/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBS	:=	`$(FREETYPE_PKG_CONFIG) --libs freetype2` -lharfbuzz -lpng -lbz2 -lz -lglad $(GRAPHICS_LIBS) -lnx -lm

#---------------------------------------------------------------------------------
LIBDIRS	:= $(PORTLIBS) $(LIBNX)

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
			$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#---------------------------------------------------------------------------------
	export LD	:=	$(CC)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
export OFILES_SRC	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES 	:=	$(OFILES_BIN) $(OFILES_SRC)
export HFILES_BIN	:=	$(addsuffix .h,$(subst .,_,$(BINFILES)))

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

ifeq ($(strip $(CONFIG_JSON)),)
	jsons := $(wildcard *.json)
	ifneq (,$(findstring $(TARGET).json,$(jsons)))
		export APP_JSON := $(TOPDIR)/$(TARGET).json
	else
		ifneq (,$(findstring config.json,$(jsons)))
			export APP_JSON := $(TOPDIR)/config.json
		endif
	endif
else
	export APP_JSON := $(TOPDIR)/$(CONFIG_JSON)
endif

ifeq ($(strip $(ICON)),)
	icons := $(wildcard *.jpg)
	ifneq (,$(findstring $(TARGET).jpg,$(icons)))
		export APP_ICON := $(TOPDIR)/$(TARGET).jpg
	else
		ifneq (,$(findstring icon.jpg,$(icons)))
			export APP_ICON := $(TOPDIR)/icon.jpg
		endif
	endif
else
	export APP_ICON := $(TOPDIR)/$(ICON)
endif

ifeq ($(strip $(NO_ICON)),)
	export NROFLAGS += --icon=$(APP_ICON)
endif

ifeq ($(strip $(NO_NACP)),)
	export NROFLAGS += --nacp=$(CURDIR)/$(TARGET).nacp
endif

ifneq ($(APP_TITLEID),)
	export NACPFLAGS += --titleid=$(APP_TITLEID)
endif

ifneq ($(ROMFS),)
	export NROFLAGS += --romfsdir=$(CURDIR)/$(ROMFS)
endif

.PHONY: $(BUILD) clean all prepare-romfs

#---------------------------------------------------------------------------------
all: $(BUILD)

prepare-romfs:
	@mkdir -p $(TOPDIR)/$(ROMFS)
	@cp $(TOPDIR)/$(ARRIBA_DIR)/romfs/*.glsl $(TOPDIR)/$(ROMFS)/
	@cp $(TOPDIR)/shaders/*.glsl $(TOPDIR)/$(ROMFS)/
	@$(MAKE) --no-print-directory -C $(TOPDIR)/$(SERVER_DIR) PLATFORM=$(PLATFORM)
	@cp $(TOPDIR)/$(SERVER_DIR)/$(MODULE_FILE) $(TOPDIR)/$(ROMFS)/$(MODULE_FILE)

$(BUILD): prepare-romfs
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(TOPDIR)/$(ROMFS)
ifeq ($(strip $(APP_JSON)),)
	@rm -fr $(BUILD) $(TARGET).nro $(TARGET).nacp $(TARGET).elf
else
	@rm -fr $(BUILD) $(TARGET).nsp $(TARGET).nso $(TARGET).npdm $(TARGET).elf
endif


#---------------------------------------------------------------------------------
else
.PHONY:	all

DEPENDS	:=	$(OFILES:.o=.d)

#---------------------------------------------------------------------------------
ifeq ($(strip $(APP_JSON)),)

all	:	$(OUTPUT).nro

ifeq ($(strip $(NO_NACP)),)
$(OUTPUT).nro	:	$(OUTPUT).elf $(OUTPUT).nacp $(TOPDIR)/$(ROMFS)/$(MODULE_FILE)
else
$(OUTPUT).nro	:	$(OUTPUT).elf $(TOPDIR)/$(ROMFS)/$(MODULE_FILE)
endif

else

all	:	$(OUTPUT).nsp

$(OUTPUT).nsp	:	$(OUTPUT).nso $(OUTPUT).npdm

$(OUTPUT).nso	:	$(OUTPUT).elf

endif

$(OUTPUT).elf	:	$(OFILES)

$(OFILES_SRC)	: $(HFILES_BIN)

#---------------------------------------------------------------------------------
%.bin.o	%_bin.h :	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------
