#include <stdio.h>
#include <string.h>

#include "retro/gus.h"

static int tests_run;
static int tests_passed;

#define CHECK(name, condition) do { \
    tests_run++; \
    if (condition) { \
        tests_passed++; \
        printf("  [PASS] %s\n", name); \
    } else { \
        printf("  [FAIL] %s\n", name); \
    } \
} while (0)

int main(void)
{
    retro_gus_config_t config;
    retro_gus_address_t encoded;
    retro_gus_dram_allocator_t allocator;
    uint32_t address;
    uint32_t first_address;

    printf("=== GUS Core Test ===\n");

    memset(&config, 0, sizeof(config));
    CHECK("parse ULTRASND",
          retro_gus_parse_ultrasnd("240,3,5,11,7", &config));
    CHECK("parse hexadecimal port", config.port == 0x240);
    CHECK("parse DMA channels", config.dma1 == 3 && config.dma2 == 5);
    CHECK("parse IRQ lines", config.irq1 == 11 && config.irq2 == 7);
    CHECK("allow environment whitespace",
          retro_gus_parse_ultrasnd(" 220, 1, 3, 5, 11 ", &config));
    CHECK("reject truncated environment",
          !retro_gus_parse_ultrasnd("240,3,5,11", &config));
    CHECK("reject out-of-range DMA",
          !retro_gus_parse_ultrasnd("240,8,5,11,7", &config));
    CHECK("accept valid GUS routing", retro_gus_validate_config(&config));
    config.irq1 = 10;
    CHECK("reject unsupported GUS IRQ", !retro_gus_validate_config(&config));
    config.irq1 = 5;
    config.port = 0x241;
    CHECK("reject unaligned GUS port", !retro_gus_validate_config(&config));

    CHECK("clamp to 14 active voices", retro_gus_active_voices(4) == 14);
    CHECK("preserve valid voice count", retro_gus_active_voices(20) == 20);
    CHECK("clamp to 32 active voices", retro_gus_active_voices(40) == 32);
    CHECK("14 voices output at 44.1 kHz", retro_gus_output_rate(14) == 44100UL);
    CHECK("32 voices output at 19.293 kHz", retro_gus_output_rate(32) == 19293UL);
    CHECK("unity wave rate is 1024", retro_gus_wave_rate(44100, 14) == 1024);
    CHECK("half-rate wave rate is 512", retro_gus_wave_rate(22050, 14) == 512);
      CHECK("silent GF1 volume is zero", retro_gus_volume(0) == 0);
      CHECK("half GF1 volume is logarithmic", retro_gus_volume(32) == 0xEFF0);
      CHECK("full GF1 volume is maximum", retro_gus_volume(64) == 0xFFF0);
      CHECK("GF1 volume clamps", retro_gus_volume(255) == 0xFFF0);

    retro_gus_encode_address(0x12345UL, 0, &encoded);
    CHECK("encode GF1 address high word", encoded.high == 0x0246);
    CHECK("encode GF1 address low word", encoded.low == 0x8A00);
    retro_gus_encode_address(0x12345UL, 0x01E0, &encoded);
    CHECK("encode GF1 fractional address", encoded.low == 0x8BE0);

    retro_gus_dram_allocator_init(&allocator, 0x80000UL);
    CHECK("allocate first sample",
          retro_gus_dram_alloc(&allocator, 17, &first_address));
    CHECK("first sample starts at zero", first_address == 0);
    CHECK("allocate aligned second sample",
          retro_gus_dram_alloc(&allocator, 32, &address));
    CHECK("second sample is 32-byte aligned", address == 32);

    allocator.cursor = RETRO_GUS_DRAM_BANK_SIZE - 16;
    CHECK("allocate across bank boundary",
          retro_gus_dram_alloc(&allocator, 32, &address));
    CHECK("sample starts in next bank",
          address == RETRO_GUS_DRAM_BANK_SIZE);
    CHECK("reject allocation beyond capacity",
          !retro_gus_dram_alloc(&allocator, RETRO_GUS_DRAM_BANK_SIZE,
                                &address));

    printf("=== Results: %d/%d tests passed ===\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
