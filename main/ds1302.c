#include "ds1302.h"
#include <stdint.h>
#include "esp_rom_sys.h"

#define REG32(addr) (*(volatile uint32_t *)(addr))

#define IO_MUX_GPIO4   0x60090014UL
#define IO_MUX_GPIO5   0x60090018UL
#define IO_MUX_GPIO6   0x6009001CUL

#define GPIO_OUT_SET   0x60091008UL
#define GPIO_OUT_CLR   0x6009100CUL
#define GPIO_DIR_SET   0x60091024UL
#define GPIO_DIR_CLR   0x60091028UL
#define GPIO_IN_REG    0x6009103CUL

#define CLK_MASK       (1UL << 4)
#define DAT_MASK       (1UL << 5)
#define RST_MASK       (1UL << 6)
#define MUX_GPIO_OUT   0b00000000000000000001000000000000UL
#define MUX_GPIO_IN    0b00000000000000000001001000000000UL

static inline uint8_t dec2bcd(uint8_t v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
static inline uint8_t bcd2dec(uint8_t v) { return (uint8_t)(((v >> 4) * 10) + (v & 0x0F)); }

static void write_byte(uint8_t val) {
    REG32(IO_MUX_GPIO5) = MUX_GPIO_OUT;
    REG32(GPIO_DIR_SET) = DAT_MASK;
    for (uint8_t i = 0; i < 8; i++) {
        if (val & (1U << i)) REG32(GPIO_OUT_SET) = DAT_MASK;
        else                 REG32(GPIO_OUT_CLR) = DAT_MASK;
        esp_rom_delay_us(2);
        REG32(GPIO_OUT_SET) = CLK_MASK;
        esp_rom_delay_us(2);
        REG32(GPIO_OUT_CLR) = CLK_MASK;
    }
}

static uint8_t read_byte(void) {
    uint8_t val = 0;
    REG32(GPIO_DIR_CLR) = DAT_MASK;
    REG32(IO_MUX_GPIO5) = MUX_GPIO_IN;
    for (uint8_t i = 0; i < 8; i++) {
        esp_rom_delay_us(2);
        if (REG32(GPIO_IN_REG) & DAT_MASK) val |= (1U << i);
        REG32(GPIO_OUT_SET) = CLK_MASK;
        esp_rom_delay_us(2);
        REG32(GPIO_OUT_CLR) = CLK_MASK;
    }
    return val;
}

static void write_reg(uint8_t cmd, uint8_t data) {
    REG32(GPIO_OUT_CLR) = CLK_MASK;
    REG32(GPIO_OUT_SET) = RST_MASK;
    esp_rom_delay_us(4);
    write_byte(cmd);
    write_byte(data);
    REG32(GPIO_OUT_CLR) = RST_MASK;
}

static uint8_t read_reg(uint8_t cmd) {
    REG32(GPIO_OUT_CLR) = CLK_MASK;
    REG32(GPIO_OUT_SET) = RST_MASK;
    esp_rom_delay_us(4);
    write_byte(cmd);
    uint8_t res = read_byte();
    REG32(GPIO_OUT_CLR) = RST_MASK;
    return res;
}

void ds1302_init(void) {
    REG32(IO_MUX_GPIO4) = MUX_GPIO_OUT;
    REG32(IO_MUX_GPIO5) = MUX_GPIO_OUT;
    REG32(IO_MUX_GPIO6) = MUX_GPIO_OUT;
    REG32(GPIO_DIR_SET) = CLK_MASK | DAT_MASK | RST_MASK;
    REG32(GPIO_OUT_CLR) = CLK_MASK | DAT_MASK | RST_MASK;
}

bool ds1302_get_time(time_t *out_ts) {
    uint8_t sec = read_reg(0x81);
    if (sec & 0x80) return false;

    struct tm t = {0};
    t.tm_sec  = bcd2dec(sec & 0x7F);
    t.tm_min  = bcd2dec(read_reg(0x83) & 0x7F);
    t.tm_hour = bcd2dec(read_reg(0x85) & 0x3F);
    t.tm_mday = bcd2dec(read_reg(0x87) & 0x3F);
    t.tm_mon  = bcd2dec(read_reg(0x89) & 0x1F) - 1;
    t.tm_year = bcd2dec(read_reg(0x8D)) + 100;

    if (t.tm_year < 124 || t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1 || t.tm_mday > 31) {
        return false;
    }

    *out_ts = mktime(&t);
    return *out_ts > 1700000000L;
}

void ds1302_set_time(time_t ts) {
    struct tm t;
    localtime_r(&ts, &t);

    write_reg(0x8E, 0x00);
    write_reg(0x80, dec2bcd((uint8_t)t.tm_sec) & 0x7F);
    write_reg(0x82, dec2bcd((uint8_t)t.tm_min));
    write_reg(0x84, dec2bcd((uint8_t)t.tm_hour) & 0x3F);
    write_reg(0x86, dec2bcd((uint8_t)t.tm_mday));
    write_reg(0x88, dec2bcd((uint8_t)(t.tm_mon + 1)));
    write_reg(0x8A, (uint8_t)(t.tm_wday == 0 ? 7 : t.tm_wday));
    write_reg(0x8C, dec2bcd((uint8_t)(t.tm_year - 100)));
    write_reg(0x8E, 0x80);
}
