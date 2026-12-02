# Standalone GNU Make build for chaunkoushangbao.
# The STM32CubeIDE project files (.cproject/.project) still work; this
# Makefile only exists so the firmware can be rebuilt without the IDE.
#
# Usage (PowerShell):
#   .\build.ps1
# or:
#   make TOOLCHAIN="E:/stm32IDE/.../tools" -j8

TOOLCHAIN ?= E:/stm32IDE/STM32CubeIDE_2.2.0/STM32CubeIDE/plugins/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740/tools

CC      := $(TOOLCHAIN)/bin/arm-none-eabi-gcc.exe
OBJCOPY := $(TOOLCHAIN)/bin/arm-none-eabi-objcopy.exe
SIZE    := $(TOOLCHAIN)/bin/arm-none-eabi-size.exe

BUILD   := build
TARGET  := $(BUILD)/chaunkoushangbao

C_SOURCES   := $(wildcard Core/Src/*.c) $(wildcard Drivers/STM32F4xx_HAL_Driver/Src/*.c)
ASM_SOURCES := Core/Startup/startup_stm32f407zetx.s

OBJECTS := $(addprefix $(BUILD)/,$(notdir $(C_SOURCES:.c=.o)))
OBJECTS += $(addprefix $(BUILD)/,$(notdir $(ASM_SOURCES:.s=.o)))

C_INCLUDES := \
  -ICore/Inc \
  -IDrivers/STM32F4xx_HAL_Driver/Inc \
  -IDrivers/STM32F4xx_HAL_Driver/Inc/Legacy \
  -IDrivers/CMSIS/Device/ST/STM32F4xx/Include \
  -IDrivers/CMSIS/Include

CFLAGS := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard \
  -DSTM32F407xx -DUSE_HAL_DRIVER \
  -Og -g3 -Wall -fdata-sections -ffunction-sections -std=gnu11 \
  $(C_INCLUDES)

LDSCRIPT := STM32F407ZETX_FLASH.ld

LDFLAGS := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard \
  -T$(LDSCRIPT) \
  -Wl,--gc-sections -Wl,-Map=$(TARGET).map \
  -Wl,--print-memory-usage \
  -specs=nano.specs -specs=nosys.specs \
  -Wl,--start-group -lc -lm -Wl,--end-group

.PHONY: all clean

all: $(TARGET).elf $(TARGET).hex $(TARGET).bin

$(BUILD):
	@mkdir -p $(BUILD)

$(BUILD)/%.o: Core/Src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: Drivers/STM32F4xx_HAL_Driver/Src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: Core/Startup/%.s | $(BUILD)
	$(CC) $(CFLAGS) -x assembler-with-cpp -c $< -o $@

$(TARGET).elf: $(OBJECTS)
	$(CC) $(LDFLAGS) $(OBJECTS) -o $@
	$(SIZE) $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary -S $< $@

clean:
	@rm -rf $(BUILD)
