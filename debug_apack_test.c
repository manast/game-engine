#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    const uint8_t *src;
    uint32_t src_size, src_pos;
    uint8_t tag, bits_left;
} apack_state_t;

static int apack_getbit(apack_state_t *s) {
    if (s->bits_left == 0) {
        if (s->src_pos >= s->src_size) return 0;
        s->tag = s->src[s->src_pos++];
        s->bits_left = 8;
    }
    int bit = (s->tag >> 7) & 1;
    s->tag <<= 1;
    s->bits_left--;
    return bit;
}

static uint16_t apack_getgamma2(apack_state_t *s) {
    uint16_t result = 1;
    do {
        result = (result << 1) | apack_getbit(s);
    } while (apack_getbit(s));
    return result;
}

static uint8_t apack_getbyte(apack_state_t *s) {
    if (s->src_pos >= s->src_size) return 0;
    return s->src[s->src_pos++];
}

int main(int argc, char *argv[]) {
    FILE *f = fopen("build/bin/ASSETS/FM63B_RV.A2M", "rb");
    if (!f) { printf("Cannot open file\n"); return 1; }
    
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    uint8_t *data = malloc(fsize);
    fread(data, 1, fsize, f);
    fclose(f);
    
    uint32_t b0len = *(uint32_t*)(data + 16);
    const uint8_t *b0 = data + 84;
    
    uint8_t *out = calloc(500000, 1);
    uint32_t out_pos = 0;
    
    apack_state_t state = {b0, b0len, 0, 0, 0};
    apack_state_t *s = &state;
    
    int R0 = -1, LWM = 0;
    out[out_pos++] = apack_getbyte(s);
    
    int eos = 0;
    while (!eos && out_pos < 500000) {
        if (apack_getbit(s)) {
            if (apack_getbit(s)) {
                if (apack_getbit(s)) {
                    uint16_t offs = 0;
                    for (int i = 0; i < 4; i++)
                        offs = (offs << 1) | apack_getbit(s);
                    if (offs != 0 && out_pos >= offs)
                        out[out_pos] = out[out_pos - offs];
                    else
                        out[out_pos] = 0;
                    out_pos++;
                    LWM = 0;
                } else {
                    uint8_t b = apack_getbyte(s);
                    if (b == 0) { eos = 1; break; }
                    uint16_t len = 2 + (b & 1);
                    uint16_t offs = b >> 1;
                    R0 = offs;
                    for (uint16_t i = 0; i < len && out_pos < 500000; i++) {
                        out[out_pos] = (out_pos >= offs) ? out[out_pos - offs] : 0;
                        out_pos++;
                    }
                    LWM = 1;
                }
            } else {
                uint16_t offs = apack_getgamma2(s);
                uint16_t len;
                if (LWM == 0 && offs == 2) {
                    offs = R0;
                    len = apack_getgamma2(s);
                } else {
                    offs -= 3;
                    offs <<= 8;
                    offs |= apack_getbyte(s);
                    len = apack_getgamma2(s);
                    if (offs >= 32000) len++;
                    if (offs >= 1280) len++;
                    if (offs < 128) len += 2;
                    R0 = offs;
                }
                for (uint16_t i = 0; i < len && out_pos < 500000; i++) {
                    out[out_pos] = (out_pos >= offs) ? out[out_pos - offs] : 0;
                    out_pos++;
                }
                LWM = 1;
            }
        } else {
            out[out_pos++] = apack_getbyte(s);
            LWM = 0;
        }
    }
    
    printf("Decompressed B0: %u bytes\n\n", out_pos);
    
    /* Search for sequence 0,1,2,3,4,5,6,7 (pattern order) */
    printf("=== Searching for 0,1,2,3,4,5,6,7 sequence ===\n");
    for (uint32_t off = 0; off < out_pos - 8; off++) {
        if (out[off] == 0 && out[off+1] == 1 && out[off+2] == 2 && 
            out[off+3] == 3 && out[off+4] == 4 && out[off+5] == 5 &&
            out[off+6] == 6 && out[off+7] == 7) {
            printf("Found at offset %u:\n  ", off);
            for (int i = 0; i < 32; i++) printf("%02x ", out[off + i]);
            printf("\n  Context before: ");
            if (off >= 10) {
                for (int i = -10; i < 0; i++) printf("%02x ", out[off + i]);
            }
            printf("\n");
        }
    }
    
    /* Now show key offsets based on Pascal struct */
    printf("\n=== Known offsets ===\n");
    printf("songname [0]:     len=%u\n", out[0]);
    printf("composer [43]:    len=%u\n", out[43]);
    printf("instr_names [86]: first len=%u\n", out[86]);
    printf("instr_data [11051]: first 2 bytes=%02x %02x\n", out[11051], out[11052]);
    
    /* End of instr_data = 11051 + 255*14 = 14621 */
    /* In v11, maybe there's no macro tables, and pattern_order comes next? */
    printf("\n=== Data at offset 14621 (end of instr_data) ===\n");
    for (int i = 0; i < 200; i++) {
        if (i % 32 == 0) printf("%05u: ", 14621 + i);
        printf("%02x ", out[14621 + i]);
        if (i % 32 == 31) printf("\n");
    }
    
    /* Look at the pattern order area - should have 0,1,2,3... */
    /* Maybe it's at a different offset */
    printf("\n=== Non-zero regions after 14621 ===\n");
    int in_nonzero = 0;
    uint32_t region_start = 0;
    for (uint32_t off = 14621; off < out_pos; off++) {
        if (out[off] != 0 && !in_nonzero) {
            region_start = off;
            in_nonzero = 1;
        } else if (out[off] == 0 && in_nonzero) {
            if (off - region_start >= 4) {  /* At least 4 non-zero bytes */
                printf("Region %u-%u (%u bytes): ", region_start, off-1, off - region_start);
                for (uint32_t i = region_start; i < off && i < region_start + 20; i++)
                    printf("%02x ", out[i]);
                if (off - region_start > 20) printf("...");
                printf("\n");
            }
            in_nonzero = 0;
        }
    }
    
    /* Show the very end of data */
    printf("\n=== Last 50 bytes of data ===\n");
    for (uint32_t i = out_pos - 50; i < out_pos; i++) {
        printf("%02x ", out[i]);
        if ((i - (out_pos - 50)) % 25 == 24) printf("\n");
    }
    printf("\n");
    
    free(out);
    free(data);
    return 0;
}
