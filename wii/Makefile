# devkitPro application template (wii-examples), adapted for this project.
.SUFFIXES:
ifeq ($(strip $(DEVKITPPC)),)
$(error "Please set DEVKITPPC in your environment")
endif
include $(DEVKITPPC)/wii_rules

TARGET := boot
BUILD := build
SOURCES := source source/wiixplorer/GUI
INCLUDES := source/wiixplorer source/wiixplorer/GUI
DATA := data data/wiixplorer

CFLAGS = -g -O2 -Wall -Wextra -Werror $(MACHDEP) $(INCLUDE)
CXXFLAGS = $(CFLAGS) -std=gnu++11
LDFLAGS = -g $(MACHDEP) -Wl,-Map,$(notdir $@).map

# GRRLIB is built from the upstream source in CI and installed into Wii portlibs.
# Keep this link order: GRRLIB, PNGU, pkg-config dependencies, FAT and libogc.
LIBS := -lgrrlib -lpngu -lwiiupdate $(shell $(PREFIX)pkg-config freetype2 libpng libjpeg --libs) -lfat -lwiiuse -lbte -logc -lm
LIBDIRS := $(PORTLIBS) $(CURDIR)/../libwiiupdate

ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT := $(CURDIR)/$(TARGET)
export VPATH := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) $(foreach dir,$(DATA),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)

CFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES := $(notdir $(wildcard source/*.cpp)) gui_element.cpp gui_frame.cpp wiixplorer_gui_button_compat.cpp wiixplorer_gui_text_compat.cpp wiixplorer_gui_image_compat.cpp wiixplorer_gui_trigger_compat.cpp wiixplorer_gui_host.cpp
sFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
SFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.S)))
BINFILES := $(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

ifeq ($(strip $(CPPFILES)),)
export LD := $(CC)
else
export LD := $(CXX)
endif

export OFILES_BIN := $(addsuffix .o,$(BINFILES))
export OFILES_SOURCES := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(sFILES:.s=.o) $(SFILES:.S=.o)
export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)
export HFILES := $(addsuffix .h,$(subst .,_,$(BINFILES)))
export INCLUDE := $(foreach dir,$(INCLUDES),-iquote $(CURDIR)/$(dir)) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD) -I$(LIBOGC_INC)
export LIBPATHS := -L$(LIBOGC_LIB) $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export OUTPUT := $(CURDIR)/$(TARGET)

.PHONY: all clean run
all: $(BUILD)
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
$(BUILD): libwiiupdate-lib

.PHONY: libwiiupdate-lib
libwiiupdate-lib:
	@$(MAKE) --no-print-directory -C ../libwiiupdate
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).dol
run:
	wiiload $(TARGET).dol
else
DEPENDS := $(OFILES:.o=.d)
$(OUTPUT).dol: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)
$(OFILES_SOURCES) : $(HFILES)

# Embed PNG artwork and the extracted WAD templates as C arrays.
%.png.o %_png.h : %.png
	@echo $(notdir $<)
	@$(bin2o)

%.wad.o %_wad.h : %.wad
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)
endif
