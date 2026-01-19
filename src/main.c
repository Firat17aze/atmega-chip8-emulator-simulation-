#include <avr/io.h>
#include <util/delay.h>
#include <stdint.h>
#include <avr/pgmspace.h>
#include <stdlib.h>

#define MEMORY_SIZE 1024
#define PROGRAM_START 0x200
#define ROM_BASE_FLASH 0x0000
#define DISPLAY_WIDTH 64
#define DISPLAY_HEIGHT 32
#define STACK_SIZE 16
#define NUM_REGISTERS 16
#define NUM_KEYS 16
#define MAX_ROM_SIZE 3584

#define BAUD 9600
#define UBRR_VALUE ((F_CPU / 16 / BAUD) - 1)

static uint8_t chip8_memory[MEMORY_SIZE];
static uint8_t display[(DISPLAY_HEIGHT * DISPLAY_WIDTH + 7) / 8];
static uint16_t stack[STACK_SIZE];
static uint16_t rom_size = 0;

#define GET_PIXEL(x, y) (display[((y) * DISPLAY_WIDTH + (x)) / 8] & (1 << (7 - (((y) * DISPLAY_WIDTH + (x)) % 8))))
#define SET_PIXEL(x, y) (display[((y) * DISPLAY_WIDTH + (x)) / 8] |= (1 << (7 - (((y) * DISPLAY_WIDTH + (x)) % 8))))
#define CLEAR_PIXEL(x, y) (display[((y) * DISPLAY_WIDTH + (x)) / 8] &= ~(1 << (7 - (((y) * DISPLAY_WIDTH + (x)) % 8))))

typedef struct {
    uint8_t V[NUM_REGISTERS];
    uint16_t I;
    uint16_t PC;
    uint8_t stack_ptr;
    uint8_t delay_timer;
    uint8_t sound_timer;
    uint8_t keys[NUM_KEYS];
    uint8_t key_pressed;
    uint8_t draw_flag;
} chip8_cpu_t;

static chip8_cpu_t cpu;

const uint8_t test_rom[] PROGMEM = {
    0x00, 0xE0, 0xA2, 0x2A, 0x60, 0x0C, 0x61, 0x08, 0xD0, 0x1F,
    0x70, 0x09, 0xA2, 0x39, 0xD0, 0x1F, 0xA2, 0x48, 0x70, 0x08,
    0xD0, 0x1F, 0x70, 0x04, 0xA2, 0x57, 0xD0, 0x1F, 0x70, 0x08,
    0xA2, 0x66, 0xD0, 0x1F, 0x70, 0x08, 0xA2, 0x75, 0xD0, 0x1F,
    0x12, 0x28
};

const uint8_t font[80] PROGMEM = {
    0xF0, 0x90, 0x90, 0x90, 0xF0,
    0x20, 0x60, 0x20, 0x20, 0x70,
    0xF0, 0x10, 0xF0, 0x80, 0xF0,
    0xF0, 0x10, 0xF0, 0x10, 0xF0,
    0x90, 0x90, 0xF0, 0x10, 0x10,
    0xF0, 0x80, 0xF0, 0x10, 0xF0,
    0xF0, 0x80, 0xF0, 0x90, 0xF0,
    0xF0, 0x10, 0x20, 0x40, 0x40,
    0xF0, 0x90, 0xF0, 0x90, 0xF0,
    0xF0, 0x90, 0xF0, 0x10, 0xF0,
    0xF0, 0x90, 0xF0, 0x90, 0x90,
    0xE0, 0x90, 0xE0, 0x90, 0xE0,
    0xF0, 0x80, 0x80, 0x80, 0xF0,
    0xE0, 0x90, 0x90, 0x90, 0xE0,
    0xF0, 0x80, 0xF0, 0x80, 0xF0,
    0xF0, 0x80, 0xF0, 0x80, 0x80
};

void uart_init(void) {
    UBRR0H = (uint8_t)(UBRR_VALUE >> 8);
    UBRR0L = (uint8_t)(UBRR_VALUE);
    UCSR0B = (1 << RXEN0) | (1 << TXEN0);
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}

uint8_t uart_available(void) {
    return (UCSR0A & (1 << RXC0));
}

char uart_getchar(void) {
    while (!uart_available());
    return UDR0;
}

void uart_putchar(char c) {
    while (!(UCSR0A & (1 << UDRE0)));
    UDR0 = c;
}

void uart_print(const char* str) {
    while (*str != '\0') {
        uart_putchar(*str);
        str++;
    }
}

void uart_print_hex(uint8_t value) {
    uint8_t high = (value >> 4) & 0x0F;
    uint8_t low = value & 0x0F;
    char high_char = (high < 10) ? ('0' + high) : ('A' + high - 10);
    char low_char = (low < 10) ? ('0' + low) : ('A' + low - 10);
    uart_putchar(high_char);
    uart_putchar(low_char);
}

void memory_init(void) {
    for (uint16_t i = 0; i < MEMORY_SIZE; i++) {
        chip8_memory[i] = 0;
    }
    for (uint8_t i = 0; i < 80; i++) {
        chip8_memory[i] = pgm_read_byte(&font[i]);
    }
}

uint8_t memory_read(uint16_t address) {
    if (address < 0x200) {
        return chip8_memory[address];
    } else if (address >= PROGRAM_START) {
        uint16_t offset = address - PROGRAM_START;
        if (offset < rom_size) {
            return pgm_read_byte(&test_rom[offset]);
        } else if (offset < MEMORY_SIZE) {
            return chip8_memory[offset];
        }
    }
    return 0;
}

void memory_write(uint16_t address, uint8_t value) {
    if (address < 0x200) {
        chip8_memory[address] = value;
    } else if (address >= PROGRAM_START) {
        uint16_t offset = address - PROGRAM_START;
        if (offset >= rom_size && offset < MEMORY_SIZE) {
            chip8_memory[offset] = value;
        }
    }
}

void cpu_init(void) {
    for (uint8_t i = 0; i < NUM_REGISTERS; i++) {
        cpu.V[i] = 0;
    }
    cpu.I = 0;
    cpu.PC = PROGRAM_START;
    cpu.stack_ptr = 0;
    cpu.delay_timer = 0;
    cpu.sound_timer = 0;
    cpu.key_pressed = 0xFF;
    cpu.draw_flag = 0;
    for (uint8_t i = 0; i < NUM_KEYS; i++) {
        cpu.keys[i] = 0;
    }
}

void display_clear(void) {
    uint8_t display_size = (DISPLAY_HEIGHT * DISPLAY_WIDTH + 7) / 8;
    for (uint8_t i = 0; i < display_size; i++) {
        display[i] = 0;
    }
    cpu.draw_flag = 1;
}

void display_render(void) {
    uart_print("\033[2J\033[H");
    for (uint8_t y = 0; y < DISPLAY_HEIGHT; y++) {
        for (uint8_t x = 0; x < DISPLAY_WIDTH; x++) {
            uint16_t bit_index = y * DISPLAY_WIDTH + x;
            uint8_t byte_index = bit_index / 8;
            uint8_t bit_pos = 7 - (bit_index % 8);
            uint8_t pixel = 0;
            if (byte_index < sizeof(display)) {
                pixel = (display[byte_index] >> bit_pos) & 1;
            }
            uart_putchar(pixel ? '#' : ' ');
            if ((x + 1) % 32 == 0) {
                uart_putchar('\n');
            }
        }
    }
    uart_print("\r\nControls: 1234 qwer asdf zxcv (0-F)\r\n");
}

uint8_t display_draw_sprite(uint8_t x, uint8_t y, uint8_t height) {
    cpu.V[0xF] = 0;
    uint8_t max_height = height;
    if (max_height > 15) max_height = 15;
    
    for (uint8_t row = 0; row < max_height; row++) {
        uint8_t sprite_byte = memory_read(cpu.I + row);
        for (uint8_t col = 0; col < 8; col++) {
            if (sprite_byte & (0x80 >> col)) {
                uint8_t px = (x + col) % DISPLAY_WIDTH;
                uint8_t py = (y + row) % DISPLAY_HEIGHT;
                uint16_t bit_index = py * DISPLAY_WIDTH + px;
                uint8_t byte_index = bit_index / 8;
                uint8_t bit_pos = 7 - (bit_index % 8);
                
                if (byte_index < sizeof(display)) {
                    if (display[byte_index] & (1 << bit_pos)) {
                        cpu.V[0xF] = 1;
                        display[byte_index] &= ~(1 << bit_pos);
                    } else {
                        display[byte_index] |= (1 << bit_pos);
                    }
                }
            }
        }
    }
    cpu.draw_flag = 1;
    return cpu.V[0xF];
}

void input_update(void) {
    static uint32_t key_timeout = 0;
    
    if (uart_available()) {
        char key = uart_getchar();
        uint8_t key_pressed = 0xFF;
        
        switch (key) {
            case '1': cpu.keys[0x1] = 1; key_pressed = 0x1; break;
            case '2': cpu.keys[0x2] = 1; key_pressed = 0x2; break;
            case '3': cpu.keys[0x3] = 1; key_pressed = 0x3; break;
            case '4': cpu.keys[0xC] = 1; key_pressed = 0xC; break;
            case 'q': cpu.keys[0x4] = 1; key_pressed = 0x4; break;
            case 'w': cpu.keys[0x5] = 1; key_pressed = 0x5; break;
            case 'e': cpu.keys[0x6] = 1; key_pressed = 0x6; break;
            case 'r': cpu.keys[0xD] = 1; key_pressed = 0xD; break;
            case 'a': cpu.keys[0x7] = 1; key_pressed = 0x7; break;
            case 's': cpu.keys[0x8] = 1; key_pressed = 0x8; break;
            case 'd': cpu.keys[0x9] = 1; key_pressed = 0x9; break;
            case 'f': cpu.keys[0xE] = 1; key_pressed = 0xE; break;
            case 'z': cpu.keys[0xA] = 1; key_pressed = 0xA; break;
            case 'x': cpu.keys[0x0] = 1; key_pressed = 0x0; break;
            case 'c': cpu.keys[0xB] = 1; key_pressed = 0xB; break;
            case 'v': cpu.keys[0xF] = 1; key_pressed = 0xF; break;
        }
        
        if (key_pressed != 0xFF) {
            uart_print("Key pressed: 0x");
            uart_print_hex(key_pressed);
            uart_print("\r\n");
            key_timeout = 10000;
        }
    }
    
    if (key_timeout > 0) {
        key_timeout--;
    } else {
        for (uint8_t i = 0; i < NUM_KEYS; i++) {
            cpu.keys[i] = 0;
        }
    }
}

void execute_instruction(uint16_t opcode) {
    uint8_t x = (opcode >> 8) & 0x0F;
    uint8_t y = (opcode >> 4) & 0x0F;
    uint8_t n = opcode & 0x0F;
    uint8_t kk = opcode & 0xFF;
    uint16_t nnn = opcode & 0x0FFF;
    
    switch (opcode & 0xF000) {
        case 0x0000:
            if (opcode == 0x00E0) {
                display_clear();
            } else if (opcode == 0x00EE) {
                cpu.PC = stack[--cpu.stack_ptr];
            }
            break;
            
        case 0x1000:
            cpu.PC = nnn;
            break;
            
        case 0x2000:
            stack[cpu.stack_ptr++] = cpu.PC;
            cpu.PC = nnn;
            break;
            
        case 0x3000:
            if (cpu.V[x] == kk) {
                cpu.PC += 2;
            }
            break;
            
        case 0x4000:
            if (cpu.V[x] != kk) {
                cpu.PC += 2;
            }
            break;
            
        case 0x5000:
            if (cpu.V[x] == cpu.V[y]) {
                cpu.PC += 2;
            }
            break;
            
        case 0x6000:
            cpu.V[x] = kk;
            break;
            
        case 0x7000:
            cpu.V[x] += kk;
            break;
            
        case 0x8000:
            switch (n) {
                case 0x0: cpu.V[x] = cpu.V[y]; break;
                case 0x1: cpu.V[x] |= cpu.V[y]; break;
                case 0x2: cpu.V[x] &= cpu.V[y]; break;
                case 0x3: cpu.V[x] ^= cpu.V[y]; break;
                case 0x4:
                    cpu.V[0xF] = (cpu.V[x] + cpu.V[y] > 255) ? 1 : 0;
                    cpu.V[x] += cpu.V[y];
                    break;
                case 0x5:
                    cpu.V[0xF] = (cpu.V[x] > cpu.V[y]) ? 1 : 0;
                    cpu.V[x] -= cpu.V[y];
                    break;
                case 0x6:
                    cpu.V[0xF] = cpu.V[x] & 0x01;
                    cpu.V[x] >>= 1;
                    break;
                case 0x7:
                    cpu.V[0xF] = (cpu.V[y] > cpu.V[x]) ? 1 : 0;
                    cpu.V[x] = cpu.V[y] - cpu.V[x];
                    break;
                case 0xE:
                    cpu.V[0xF] = (cpu.V[x] & 0x80) ? 1 : 0;
                    cpu.V[x] <<= 1;
                    break;
            }
            break;
            
        case 0x9000:
            if (cpu.V[x] != cpu.V[y]) {
                cpu.PC += 2;
            }
            break;
            
        case 0xA000:
            cpu.I = nnn;
            break;
            
        case 0xB000:
            cpu.PC = nnn + cpu.V[0];
            break;
            
        case 0xC000:
            cpu.V[x] = (cpu.V[x] ^ cpu.V[y] ^ cpu.delay_timer) & kk;
            break;
            
        case 0xD000:
            display_draw_sprite(cpu.V[x], cpu.V[y], n);
            break;
            
        case 0xE000:
            if (kk == 0x9E) {
                if (cpu.keys[cpu.V[x]]) {
                    cpu.PC += 2;
                }
            } else if (kk == 0xA1) {
                if (!cpu.keys[cpu.V[x]]) {
                    cpu.PC += 2;
                }
            }
            break;
            
        case 0xF000:
            switch (kk) {
                case 0x07:
                    cpu.V[x] = cpu.delay_timer;
                    break;
                case 0x0A:
                    cpu.PC -= 2;
                    for (uint8_t i = 0; i < NUM_KEYS; i++) {
                        if (cpu.keys[i]) {
                            cpu.V[x] = i;
                            cpu.PC += 2;
                            break;
                        }
                    }
                    break;
                case 0x15:
                    cpu.delay_timer = cpu.V[x];
                    break;
                case 0x18:
                    cpu.sound_timer = cpu.V[x];
                    break;
                case 0x1E:
                    cpu.I += cpu.V[x];
                    break;
                case 0x29:
                    cpu.I = cpu.V[x] * 5;
                    break;
                case 0x33:
                    memory_write(cpu.I, cpu.V[x] / 100);
                    memory_write(cpu.I + 1, (cpu.V[x] / 10) % 10);
                    memory_write(cpu.I + 2, cpu.V[x] % 10);
                    break;
                case 0x55:
                    for (uint8_t i = 0; i <= x; i++) {
                        memory_write(cpu.I + i, cpu.V[i]);
                    }
                    break;
                case 0x65:
                    for (uint8_t i = 0; i <= x; i++) {
                        cpu.V[i] = memory_read(cpu.I + i);
                    }
                    break;
            }
            break;
    }
}

void load_rom(const uint8_t* rom_data, uint16_t size) {
    rom_size = size;
}

int main(void) {
    uart_init();
    _delay_ms(2000);
    
    uart_print("CHIP-8 Starting...\r\n");
    _delay_ms(100);
    
    memory_init();
    uart_print("Memory initialized\r\n");
    _delay_ms(100);
    
    cpu_init();
    uart_print("CPU initialized\r\n");
    _delay_ms(100);
    
    uart_print("About to clear display...\r\n");
    _delay_ms(50);
    display_clear();
    uart_print("Display cleared\r\n");
    _delay_ms(100);
    
    load_rom(test_rom, sizeof(test_rom));
    uart_print("ROM loaded, size: ");
    uart_print_hex((uint8_t)(rom_size >> 8));
    uart_print_hex((uint8_t)(rom_size & 0xFF));
    uart_print("\r\n");
    _delay_ms(100);
    
    uart_print("Starting emulation...\r\n\r\n");
    _delay_ms(500);
    
    uint32_t cycle_count = 0;
    uint32_t timer_count = 0;
    
    uart_print("Entering main loop\r\n");
    
    uint16_t test_opcode = (memory_read(PROGRAM_START) << 8) | memory_read(PROGRAM_START + 1);
    uart_print("First opcode: 0x");
    uart_print_hex((uint8_t)(test_opcode >> 8));
    uart_print_hex((uint8_t)(test_opcode & 0xFF));
    uart_print("\r\n");
    _delay_ms(200);
    
    while (1) {
        if (cpu.PC >= PROGRAM_START + rom_size + MEMORY_SIZE) {
            uart_print("PC out of bounds, stopping\r\n");
            break;
        }
        
        uint16_t opcode = (memory_read(cpu.PC) << 8) | memory_read(cpu.PC + 1);
        cpu.PC += 2;
        
        execute_instruction(opcode);
        
        input_update();
        
        cycle_count++;
        if (cycle_count % 10 == 0) {
            timer_count++;
            if (timer_count >= 1667) {
                timer_count = 0;
                if (cpu.delay_timer > 0) {
                    cpu.delay_timer--;
                }
                if (cpu.sound_timer > 0) {
                    cpu.sound_timer--;
                }
            }
        }
        
        if (cpu.draw_flag) {
            display_render();
            cpu.draw_flag = 0;
            _delay_ms(50);
        }
        
        _delay_us(100);
    }
    
    return 0;
}
