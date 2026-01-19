# CHIP-8 Emulator for Arduino Uno

This is a bare-metal CHIP-8 emulator written in pure C for the Arduino Uno (ATmega328P). The Arduino runs classic CHIP-8 games and sends the 64x32 pixel display to your computer's terminal as ASCII art over USB serial, while keyboard input from your laptop controls the games. The emulator stores game ROMs in flash memory and uses optimized bit-packing to fit within the Arduino's 2KB RAM constraint, implementing all CHIP-8 opcodes including graphics, input handling, and timing systems. To use it, simply upload the firmware, open the serial monitor at 9600 baud, and watch the games render in real-time as you control them with your keyboard.

## How to Run

### Step 1: Build the Project
```bash
python3 -m platformio run
```

### Step 2: Upload to Arduino Uno
Connect your Arduino Uno via USB, then:
```bash
python3 -m platformio run --target upload
```

### Step 3: Open Serial Monitor
Open the serial monitor at **9600 baud**:

**Option A: Using PlatformIO CLI**
```bash
python3 -m platformio device monitor --baud 9600
```

**Option B: Using Arduino IDE**
- Tools → Serial Monitor
- Set baud rate to 9600

**Option C: Using screen (macOS/Linux)**
```bash
screen /dev/ttyUSB0 9600
# or
screen /dev/tty.usbserial-* 9600
```

### Step 4: Control the Emulator
Once running, use your keyboard:
- `1 2 3 4` = Keys 1, 2, 3, C
- `q w e r` = Keys 4, 5, 6, D  
- `a s d f` = Keys 7, 8, 9, E
- `z x c v` = Keys A, 0, B, F

## Project Structure

- `src/main.c` - Complete CHIP-8 emulator implementation
- `platformio.ini` - PlatformIO configuration

## Features

- ✅ Complete CPU emulation (all CHIP-8 opcodes)
- ✅ 64x32 display rendered as ASCII in terminal
- ✅ Keyboard input via serial
- ✅ Timer system (60Hz)
- ✅ Font rendering
- ✅ Memory optimized for ATmega328P constraints
