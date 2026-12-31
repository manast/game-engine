/*
 * Retro Game Engine - Reality Adlib Tracker (RAD) Player API
 *
 * Plays .RAD music files through OPL2/OPL3 hardware.
 * Supports RAD v1.0 and v2.1 formats.
 */
#ifndef RETRO_RAD_PLAYER_H
#define RETRO_RAD_PLAYER_H

#include <stdint.h>
#include <retro/opl.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * ERROR CODES
 *============================================================================*/

#define RAD_OK                  0
#define RAD_ERR_NO_OPL          1
#define RAD_ERR_FILE_NOT_FOUND  2
#define RAD_ERR_BAD_FORMAT      3
#define RAD_ERR_BAD_VERSION     4
#define RAD_ERR_BAD_DATA        5
#define RAD_ERR_NO_MEMORY       6
#define RAD_ERR_ALREADY_INIT    7
#define RAD_ERR_NOT_INIT        8
#define RAD_ERR_NOT_LOADED      9

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

int retro_rad_init(uint16_t opl_port);
void retro_rad_shutdown(void);

/*============================================================================
 * LOADING
 *============================================================================*/

int retro_rad_load(const char *filename);
int retro_rad_load_mem(const uint8_t *data, uint32_t size);     /* copies it */

/* Plays the data where it is, without a copy. Its last byte must be a zero that
 * is not part of the tune, and `size` counts it. With `owned` the player frees
 * the data when it unloads the tune. If this fails, the data is still yours. */
int retro_rad_use(uint8_t *data, uint32_t size, uint8_t owned);
void retro_rad_unload(void);

/*============================================================================
 * PLAYBACK CONTROL
 *============================================================================*/

int retro_rad_play(void);
void retro_rad_stop(void);
void retro_rad_set_paused(uint8_t paused);
void retro_rad_set_looping(uint8_t loop);
void retro_rad_set_position(uint8_t order, uint8_t line);
void retro_rad_tick(void);

/*============================================================================
 * QUERIES
 *============================================================================*/

uint8_t retro_rad_is_playing(void);
uint8_t retro_rad_is_paused(void);
uint8_t retro_rad_is_loaded(void);
uint8_t retro_rad_get_opl_type(void);
const char *retro_rad_get_description(void);
uint8_t retro_rad_get_speed(void);
uint8_t retro_rad_get_order(void);
uint8_t retro_rad_get_order_count(void);
uint8_t retro_rad_get_line(void);
uint8_t retro_rad_get_pattern(void);
uint16_t retro_rad_get_hertz(void);

/*============================================================================
 * VOLUME
 *============================================================================*/

void retro_rad_set_volume(uint8_t volume);
uint8_t retro_rad_get_volume(void);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_RAD_PLAYER_H */
