##############################################################################
# NUCLEO-H753ZI BT.656 focus / autofocus firmware
#
# GNU Arm Embedded toolchain + GNU make. The default TOOLCHAIN path points at
# the compiler bundled with STM32CubeIDE 2.2.0; override it on the command line
# or in the environment if your installation differs:
#
#   make TOOLCHAIN=/path/to/arm-none-eabi/bin
#   make clean
#   make -j8
##############################################################################

TARGET        := NucleoH753_BT656_AF
BUILD_DIR     := build

# Use the toolchain given on the command line / environment. If none is given,
# fall back to the STM32CubeIDE 2.2.0 install used during development (when it
# exists), otherwise rely on arm-none-eabi-gcc being on PATH (CubeIDE sets this
# up for imported Makefile projects).
TOOLCHAIN     ?=
ifeq ($(strip $(TOOLCHAIN)),)
  CUBEIDE_GCC := C:/ST/STM32CubeIDE_2.2.0/STM32CubeIDE/plugins/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740/tools/bin
  ifneq ($(wildcard $(CUBEIDE_GCC)/arm-none-eabi-gcc.exe),)
    TOOLCHAIN := $(CUBEIDE_GCC)
  endif
endif

ifeq ($(strip $(TOOLCHAIN)),)
  CC            := arm-none-eabi-gcc
  OBJCOPY       := arm-none-eabi-objcopy
  SIZE          := arm-none-eabi-size
else
  CC            := $(TOOLCHAIN)/arm-none-eabi-gcc.exe
  OBJCOPY       := $(TOOLCHAIN)/arm-none-eabi-objcopy.exe
  SIZE          := $(TOOLCHAIN)/arm-none-eabi-size.exe
endif
AS            := $(CC)

LDSCRIPT      := STM32H753ZITX_FLASH.ld

C_SOURCES := \
  Core/Src/main.c \
  Core/Src/stm32h7xx_it.c \
  Core/Src/syscalls.c \
  MCAL/Src/mcal_clock.c \
  MCAL/Src/mcal_dcmi.c \
  MCAL/Src/mcal_gpio.c \
  MCAL/Src/mcal_mpu.c \
  MCAL/Src/mcal_time.c \
  MCAL/Src/mcal_uart.c \
  ECUAL/Src/bsp_led.c \
  ECUAL/Src/motor.c \
  Services/Src/bt656_luma.c \
  Services/Src/cli.c \
  Services/Src/focus_capture.c \
  Services/Src/focus_metric.c \
  Services/Src/focus_sweep.c \
  Services/Src/telemetry.c \
  APP/Src/app.c \
  APP/Src/app_cli.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_cortex.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_dcmi.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_dma.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_dma_ex.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_flash.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_flash_ex.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_gpio.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_pwr.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_pwr_ex.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_rcc.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_rcc_ex.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_uart.c \
  Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_hal_uart_ex.c \
  Drivers/CMSIS/Device/ST/STM32H7xx/Source/Templates/system_stm32h7xx.c

ASM_SOURCES := Drivers/CMSIS/Device/ST/STM32H7xx/Source/Templates/gcc/startup_stm32h753xx.s

# Object names are flattened into build/; all source basenames are unique.
OBJECTS := $(addprefix $(BUILD_DIR)/,$(notdir $(C_SOURCES:.c=.o)))
OBJECTS += $(addprefix $(BUILD_DIR)/,$(notdir $(ASM_SOURCES:.s=.o)))

vpath %.c $(sort $(dir $(C_SOURCES)))
vpath %.s $(sort $(dir $(ASM_SOURCES)))

C_INCLUDES := \
  -ICore/Inc \
  -IMCAL/Inc \
  -IECUAL/Inc \
  -IServices/Inc \
  -IAPP/Inc \
  -IDrivers/STM32H7xx_HAL_Driver/Inc \
  -IDrivers/STM32H7xx_HAL_Driver/Inc/Legacy \
  -IDrivers/CMSIS/Device/ST/STM32H7xx/Include \
  -IDrivers/CMSIS/Include

C_DEFS := -DUSE_HAL_DRIVER -DSTM32H753xx -DHSE_VALUE=8000000UL

CPU := -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard

CFLAGS := $(CPU) $(C_DEFS) $(C_INCLUDES) \
  -std=gnu11 -O2 -g3 \
  -Wall -Wextra -Wshadow -Wdouble-promotion \
  -ffunction-sections -fdata-sections -fno-common \
  -MMD -MP

ASFLAGS := $(CPU) $(C_DEFS) $(C_INCLUDES) -g3 -x assembler-with-cpp

LDFLAGS := $(CPU) -T$(LDSCRIPT) -specs=nano.specs \
  -Wl,-Map=$(BUILD_DIR)/$(TARGET).map,--cref \
  -Wl,--gc-sections \
  -Wl,--print-memory-usage \
  -Wl,--no-warn-rwx-segments \
  -lm

.PHONY: all clean size flash

all: $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin

$(BUILD_DIR)/%.o: %.c Makefile | $(BUILD_DIR)
	@echo "  CC      $<"
	@$(CC) -c $(CFLAGS) $< -o $@

$(BUILD_DIR)/%.o: %.s Makefile | $(BUILD_DIR)
	@echo "  AS      $<"
	@$(AS) -c $(ASFLAGS) $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJECTS) $(LDSCRIPT) Makefile
	@echo "  LD      $@"
	@$(CC) $(OBJECTS) $(LDFLAGS) -o $@
	@$(SIZE) $@

$(BUILD_DIR)/$(TARGET).hex: $(BUILD_DIR)/$(TARGET).elf
	@$(OBJCOPY) -O ihex $< $@

$(BUILD_DIR)/$(TARGET).bin: $(BUILD_DIR)/$(TARGET).elf
	@$(OBJCOPY) -O binary -S $< $@

$(BUILD_DIR):
	@mkdir $(BUILD_DIR)

size: $(BUILD_DIR)/$(TARGET).elf
	@$(SIZE) -A -x $<

# Requires STM32CubeProgrammer / ST-LINK tools in PATH.
flash: $(BUILD_DIR)/$(TARGET).elf
	STM32_Programmer_CLI -c port=SWD -w $(BUILD_DIR)/$(TARGET).elf -v -rst

clean:
	@rm -rf "$(BUILD_DIR)"

-include $(OBJECTS:.o=.d)
