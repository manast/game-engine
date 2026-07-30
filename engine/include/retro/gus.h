#ifndef RETRO_GUS_H
#define RETRO_GUS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RETRO_GUS_MIN_ACTIVE_VOICES 14
#define RETRO_GUS_MAX_ACTIVE_VOICES 32
#define RETRO_GUS_DRAM_BANK_SIZE    0x40000UL
#define RETRO_GUS_DRAM_ALIGNMENT    32UL

#define RETRO_GUS_UPDATE_FREQUENCY  0x01
#define RETRO_GUS_UPDATE_VOLUME     0x02

typedef struct {
    uint16_t port;
    uint8_t dma1;
    uint8_t dma2;
    uint8_t irq1;
    uint8_t irq2;
} retro_gus_config_t;

typedef struct {
    uint16_t high;
    uint16_t low;
} retro_gus_address_t;

typedef struct {
    uint32_t capacity;
    uint32_t cursor;
} retro_gus_dram_allocator_t;

typedef enum {
    RETRO_GUS_OK = 0,
    RETRO_GUS_ERR_ENV,
    RETRO_GUS_ERR_CONFIG,
    RETRO_GUS_ERR_NOT_FOUND,
    RETRO_GUS_ERR_NO_DRAM,
    RETRO_GUS_ERR_NOT_INITIALIZED,
    RETRO_GUS_ERR_RANGE
} retro_gus_error_t;

typedef struct {
    uint32_t start;
    uint32_t loop_start;
    uint32_t end;
    uint32_t position;
    uint32_t frequency;
    uint8_t volume;
    uint8_t pan;
    uint8_t looping;
} retro_gus_voice_t;

typedef struct {
    uint32_t start;
    uint32_t loop_start;
    uint32_t end;
    uint32_t position;
    uint32_t frequency;
    uint8_t volume;
    uint8_t pan;
    uint8_t looping;
    uint8_t voice;
} retro_gus_voice_start_t;

typedef struct {
    uint16_t frequency;
    uint8_t voice;
    uint8_t volume;
    uint8_t flags;
    uint8_t reserved;
} retro_gus_voice_update_t;

int retro_gus_parse_ultrasnd(const char *value, retro_gus_config_t *config);
int retro_gus_validate_config(const retro_gus_config_t *config);
uint8_t retro_gus_active_voices(uint8_t requested);
uint32_t retro_gus_output_rate(uint8_t active_voices);
uint16_t retro_gus_wave_rate(uint32_t sample_rate, uint8_t active_voices);
uint16_t retro_gus_volume(uint8_t volume);
void retro_gus_encode_address(uint32_t byte_address, uint16_t fraction,
                              retro_gus_address_t *encoded);

void retro_gus_dram_allocator_init(retro_gus_dram_allocator_t *allocator,
                                   uint32_t capacity);
int retro_gus_dram_alloc(retro_gus_dram_allocator_t *allocator,
                         uint32_t size, uint32_t *address);

retro_gus_error_t retro_gus_init(const retro_gus_config_t *config);
void retro_gus_shutdown(void);
int retro_gus_is_initialized(void);
uint32_t retro_gus_get_dram_size(void);
uint8_t retro_gus_get_active_voices(void);
retro_gus_error_t retro_gus_set_active_voices(uint8_t voices);
retro_gus_error_t retro_gus_upload(uint32_t address,
                                   const uint8_t *source,
                                   uint32_t length);

retro_gus_error_t retro_gus_voice_start(uint8_t voice,
                                        const retro_gus_voice_t *params);
retro_gus_error_t retro_gus_voice_start_batch(
    const retro_gus_voice_start_t *starts, uint16_t count);
void retro_gus_voice_stop(uint8_t voice);
void retro_gus_voice_set_frequency(uint8_t voice, uint32_t frequency);
void retro_gus_voice_set_volume(uint8_t voice, uint8_t volume);
void retro_gus_voice_set_pan(uint8_t voice, uint8_t pan);
void retro_gus_voice_update_batch(const retro_gus_voice_update_t *updates,
                                  uint16_t count);

retro_gus_error_t retro_gus_timer_start(uint8_t bpm);
retro_gus_error_t retro_gus_timer_set_bpm(uint8_t bpm);
void retro_gus_timer_stop(void);
uint8_t retro_gus_timer_take_ticks(void);
uint16_t retro_gus_get_timer_overruns(void);
uint8_t retro_gus_get_timer_peak_pending(void);

#ifdef __cplusplus
}
#endif

#endif
