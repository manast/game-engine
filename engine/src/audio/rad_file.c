/*
 * Reads a RAD tune from a file. It is a file of its own so that a program with
 * its tune in memory does not link the C library's file functions.
 */
#include <stdio.h>
#include <stdlib.h>
#include <retro/rad_player.h>

int retro_rad_load(const char *filename)
{
    FILE *fp;
    long size;
    uint8_t *data;
    int err = RAD_ERR_BAD_DATA;

    fp = fopen(filename, "rb");
    if (!fp) return RAD_ERR_FILE_NOT_FOUND;
    fseek(fp, 0, SEEK_END);
    size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (size <= 0 || size > 65534L) {
        fclose(fp);
        return RAD_ERR_BAD_FORMAT;
    }
    data = (uint8_t *)malloc((size_t)size + 1);
    if (!data) {
        fclose(fp);
        return RAD_ERR_NO_MEMORY;
    }
    if (fread(data, 1, (size_t)size, fp) == (size_t)size) {
        data[size] = 0;
        err = retro_rad_use(data, (uint32_t)size + 1, 1);
    }
    fclose(fp);
    if (err != RAD_OK) free(data);
    return err;
}
