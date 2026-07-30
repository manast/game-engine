#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <dos.h>
#include <conio.h>

#define CHECK_FRAMES 67
#define BENCH_FRAMES 256
#define CHECK_CHANNELS 4

typedef struct {
    uint16_t smp_off;
    uint16_t smp_seg;
    uint16_t smp_ofs;
    uint8_t smp_frac;
    uint8_t add_frac;
    uint16_t add_int;
    uint16_t vol_near;
    uint16_t smp_end;
    uint16_t loop_start;
    uint16_t loop_end;
    uint8_t active;
    uint8_t pad;
} mix_state_t;

extern void mod_mix_all_asm(
    uint8_t __far *dma_buffer,
    uint16_t length,
    void __near *states,
    uint16_t num_channels,
    int16_t __near *mix_buffer,
    uint16_t interpolation);
#pragma aux mod_mix_all_asm parm caller [] modify [ax bx cx dx si di es ds]

static int8_t __far g_samples[CHECK_CHANNELS][256];
static int8_t g_volume[CHECK_CHANNELS][256];
static mix_state_t g_reference_states[CHECK_CHANNELS];
static mix_state_t g_fused_states[CHECK_CHANNELS];
static int16_t g_reference_mix[BENCH_FRAMES];
static int16_t g_fused_mix[BENCH_FRAMES];
static uint8_t __far g_fused_output[BENCH_FRAMES];
static uint8_t g_reference_output[BENCH_FRAMES];

static int g_checks;
static int g_failures;

static uint8_t convert_sample(int16_t value)
{
    if (value < -128) value = -128;
    if (value > 127) value = 127;
    return (uint8_t)(value + 128);
}

static void initialize_tables(void)
{
    uint16_t sample;
    uint16_t channel;

    for (channel = 0; channel < CHECK_CHANNELS; channel++) {
        for (sample = 0; sample < 256; sample++) {
            int16_t value = (int8_t)(uint8_t)sample;

            g_samples[channel][sample] = (int8_t)(
                (value * (int16_t)(channel + 1) + 37 * channel) & 0xFF);
            g_volume[channel][sample] = (int8_t)(
                ((int16_t)(int8_t)(uint8_t)sample *
                 (int16_t)(64 - channel * 9)) >> 6);
        }
    }

    g_samples[0][0] = -128;
    g_samples[0][1] = 127;
    g_samples[0][2] = 127;
    g_samples[0][3] = -128;
}

static void initialize_states(uint16_t active_mask,
                              uint16_t looping,
                              uint16_t final_ends_early)
{
    uint16_t channel;

    memset(g_reference_states, 0, sizeof(g_reference_states));
    for (channel = 0; channel < CHECK_CHANNELS; channel++) {
        mix_state_t *state = &g_reference_states[channel];

        state->smp_off = FP_OFF(g_samples[channel]);
        state->smp_seg = FP_SEG(g_samples[channel]);
        state->smp_ofs = channel;
        state->smp_frac = (uint8_t)(17 + channel * 41);
        state->add_frac = (uint8_t)(37 + channel * 29);
        state->add_int = channel & 1;
        state->vol_near = (uint16_t)(void __near *)g_volume[channel];
        state->smp_end = final_ends_early && channel == 3 ? 11 : 256;
        state->loop_start = looping ? 3 : 0xFFFF;
        state->loop_end = looping ? 29 : 0xFFFF;
        state->active = (active_mask & (1U << channel)) != 0;
    }
    memcpy(g_fused_states, g_reference_states, sizeof(g_fused_states));
}

static void run_case(const char *name,
                     uint16_t length,
                     uint16_t active_mask,
                     uint16_t looping,
                     uint16_t final_ends_early,
                     uint16_t interpolation)
{
    uint16_t index;
    int passed = 1;

    initialize_states(active_mask, looping, final_ends_early);
    memset(g_reference_mix, 0, sizeof(g_reference_mix));
    memset(g_fused_mix, 0x5A, sizeof(g_fused_mix));
    _fmemset(g_fused_output, 0xA5, sizeof(g_fused_output));

    mod_mix_all_asm((uint8_t __far *)0L, length,
                    (void __near *)g_reference_states, CHECK_CHANNELS,
                    (int16_t __near *)g_reference_mix, interpolation);
    for (index = 0; index < length; index++) {
        g_reference_output[index] = convert_sample(g_reference_mix[index]);
    }

    mod_mix_all_asm(g_fused_output, length,
                    (void __near *)g_fused_states, CHECK_CHANNELS,
                    (int16_t __near *)g_fused_mix, interpolation);

    for (index = 0; index < length; index++) {
        if (g_fused_output[index] != g_reference_output[index]) {
            printf("  %s byte %u: expected %u, got %u\n",
                   name, index, g_reference_output[index],
                   g_fused_output[index]);
            passed = 0;
            break;
        }
    }
    for (index = 0; index < CHECK_CHANNELS; index++) {
        if (g_fused_states[index].smp_ofs !=
                g_reference_states[index].smp_ofs ||
            g_fused_states[index].smp_frac !=
                g_reference_states[index].smp_frac) {
            printf("  %s state %u differs\n", name, index);
            passed = 0;
            break;
        }
    }

    g_checks++;
    if (!passed) g_failures++;
    printf("[%-28s] %s\n", name, passed ? "PASS" : "FAIL");
}

static void run_exact_interpolation_case(void)
{
    int passed;

    initialize_states(0x1, 0, 0);
    g_fused_states[0].smp_ofs = 0;
    g_fused_states[0].smp_frac = 128;
    g_fused_states[0].add_int = 0;
    g_fused_states[0].add_frac = 0;
    memset(g_fused_mix, 0, sizeof(g_fused_mix));
    _fmemset(g_fused_output, 0xA5, sizeof(g_fused_output));

    mod_mix_all_asm(g_fused_output, 4,
                    (void __near *)g_fused_states, CHECK_CHANNELS,
                    (int16_t __near *)g_fused_mix, 1);

    /* -128 + ((127 - -128) * 128 >> 8) = -1; unsigned DMA = 127. */
    passed = g_fused_output[0] == 127;
    if (!passed) {
        printf("  exact signed interpolation: expected 127, got %u\n",
               g_fused_output[0]);
    }
    g_checks++;
    if (!passed) g_failures++;
    printf("[%-28s] %s\n", "exact signed interpolation",
           passed ? "PASS" : "FAIL");
}

static int16_t interpolation_correction(int16_t delta, uint8_t fraction)
{
    int32_t product = (int32_t)delta * fraction;

    if (product < 0) {
        return (int16_t)-(((-product) + 255L) / 256L);
    }
    return (int16_t)(product / 256L);
}

static void run_recurrence_case(const char *name,
                                uint16_t looping,
                                uint16_t start_offset,
                                uint16_t end_offset,
                                uint8_t start_fraction,
                                uint8_t add_fraction,
                                uint16_t length)
{
    uint16_t sample_offset = start_offset;
    uint8_t sample_fraction = start_fraction;
    uint16_t index;
    int passed = 1;

    initialize_states(0x1, looping, 0);
    g_fused_states[0].smp_ofs = start_offset;
    g_fused_states[0].smp_frac = start_fraction;
    g_fused_states[0].add_int = 0;
    g_fused_states[0].add_frac = add_fraction;
    g_fused_states[0].smp_end = end_offset;
    g_fused_states[0].loop_start = looping ? 3 : 0xFFFF;
    g_fused_states[0].loop_end = looping ? end_offset : 0xFFFF;
    _fmemset(g_fused_output, 0xA5, sizeof(g_fused_output));

    for (index = 0; index < length; index++) {
        int8_t sample;
        uint16_t next_fraction;

        if (sample_offset >= end_offset) {
            if (looping) {
                sample_offset = 3;
            } else {
                g_reference_output[index] = 128;
                continue;
            }
        }

        sample = g_samples[0][sample_offset];
        if (sample_offset + 1 < end_offset) {
            int8_t next_sample = g_samples[0][sample_offset + 1];
            int16_t correction = interpolation_correction(
                (int16_t)next_sample - sample, sample_fraction);
            sample = (int8_t)(sample + correction);
        }
        g_reference_output[index] =
            (uint8_t)(g_volume[0][(uint8_t)sample] + 128);

        next_fraction = (uint16_t)sample_fraction + add_fraction;
        sample_fraction = (uint8_t)next_fraction;
        sample_offset += next_fraction >> 8;
    }

    mod_mix_all_asm(g_fused_output, length,
                    (void __near *)g_fused_states, CHECK_CHANNELS,
                    (int16_t __near *)g_fused_mix, 1);

    for (index = 0; index < length; index++) {
        if (g_fused_output[index] != g_reference_output[index]) {
            printf("  %s byte %u: expected %u, got %u\n",
                   name, index, g_reference_output[index],
                   g_fused_output[index]);
            passed = 0;
            break;
        }
    }
    if (g_fused_states[0].smp_ofs != sample_offset ||
        g_fused_states[0].smp_frac != sample_fraction) {
        printf("  %s state: expected %u:%u, got %u:%u\n",
               name, sample_offset, sample_fraction,
               g_fused_states[0].smp_ofs,
               g_fused_states[0].smp_frac);
        passed = 0;
    }

    g_checks++;
    if (!passed) g_failures++;
    printf("[%-28s] %s\n", name, passed ? "PASS" : "FAIL");
}

static void run_fused_recurrence_case(const char *name,
                                      uint16_t looping,
                                      uint16_t final_ends_early)
{
    static const uint8_t increments[CHECK_CHANNELS] = {37, 71, 109, 173};
    uint16_t offsets[CHECK_CHANNELS];
    uint8_t fractions[CHECK_CHANNELS];
    uint16_t ends[CHECK_CHANNELS];
    uint16_t frame;
    uint16_t channel;
    int passed = 1;

    initialize_states(0xF, 0, 0);
    for (channel = 0; channel < CHECK_CHANNELS; channel++) {
        mix_state_t *state = &g_fused_states[channel];

        state->smp_ofs = channel * 2;
        state->smp_frac = (uint8_t)(17 + channel * 41);
        state->add_int = 0;
        state->add_frac = increments[channel];
        state->smp_end = final_ends_early && channel == 3 ? 7 : 29;
        state->loop_start = looping ? 0 : 0xFFFF;
        state->loop_end = looping ? state->smp_end : 0xFFFF;
        offsets[channel] = state->smp_ofs;
        fractions[channel] = state->smp_frac;
        ends[channel] = state->smp_end;
    }
    _fmemset(g_fused_output, 0xA5, sizeof(g_fused_output));

    for (frame = 0; frame < CHECK_FRAMES; frame++) {
        int16_t mixed = 0;

        for (channel = 0; channel < CHECK_CHANNELS; channel++) {
            int8_t sample;
            uint16_t next_fraction;

            if (offsets[channel] >= ends[channel]) {
                if (looping) {
                    offsets[channel] = 0;
                } else {
                    continue;
                }
            }

            sample = g_samples[channel][offsets[channel]];
            if (offsets[channel] + 1 < ends[channel]) {
                int8_t next_sample =
                    g_samples[channel][offsets[channel] + 1];
                int16_t correction = interpolation_correction(
                    (int16_t)next_sample - sample, fractions[channel]);
                sample = (int8_t)(sample + correction);
            }
            mixed += g_volume[channel][(uint8_t)sample];

            next_fraction =
                (uint16_t)fractions[channel] + increments[channel];
            fractions[channel] = (uint8_t)next_fraction;
            offsets[channel] += next_fraction >> 8;
        }
        g_reference_output[frame] = convert_sample(mixed);
    }

    mod_mix_all_asm(g_fused_output, CHECK_FRAMES,
                    (void __near *)g_fused_states, CHECK_CHANNELS,
                    (int16_t __near *)g_fused_mix, 1);

    for (frame = 0; frame < CHECK_FRAMES; frame++) {
        if (g_fused_output[frame] != g_reference_output[frame]) {
            printf("  %s byte %u: expected %u, got %u\n",
                   name, frame, g_reference_output[frame],
                   g_fused_output[frame]);
            passed = 0;
            break;
        }
    }
    for (channel = 0; channel < CHECK_CHANNELS; channel++) {
        if (g_fused_states[channel].smp_ofs != offsets[channel] ||
            g_fused_states[channel].smp_frac != fractions[channel]) {
            printf("  %s state %u: expected %u:%u, got %u:%u\n",
                   name, channel, offsets[channel], fractions[channel],
                   g_fused_states[channel].smp_ofs,
                   g_fused_states[channel].smp_frac);
            passed = 0;
            break;
        }
    }

    g_checks++;
    if (!passed) g_failures++;
    printf("[%-28s] %s\n", name, passed ? "PASS" : "FAIL");
}

static uint16_t read_pit_count(void)
{
    uint16_t count;

    outp(0x43, 0x00);
    count = inp(0x40);
    count |= (uint16_t)inp(0x40) << 8;
    return count;
}

static void initialize_benchmark_states(uint8_t base_increment)
{
    uint16_t channel;

    initialize_states(0xF, 0, 0);
    for (channel = 0; channel < CHECK_CHANNELS; channel++) {
        mix_state_t *state = &g_fused_states[channel];

        state->smp_ofs = channel;
        state->smp_frac = (uint8_t)(channel * 47);
        state->add_int = 0;
        state->add_frac = base_increment
            ? (uint8_t)(base_increment + channel * 12)
            : 0;
        state->smp_end = 256;
        state->loop_start = 0;
        state->loop_end = 256;
    }
}

static void benchmark_recurrence(void)
{
    uint16_t nearest_start;
    uint16_t nearest_end;
    uint16_t interpolation_start;
    uint16_t interpolation_end;
    uint16_t nearest_ticks;
    uint16_t interpolation_ticks;
    uint16_t stationary_start;
    uint16_t stationary_end;
    uint16_t stationary_ticks;
    uint32_t percent;
    uint32_t stationary_percent;

    initialize_benchmark_states(37);
    mod_mix_all_asm(g_fused_output, BENCH_FRAMES,
                    (void __near *)g_fused_states, CHECK_CHANNELS,
                    (int16_t __near *)g_fused_mix, 0);

    _disable();
    outp(0x43, 0x34);
    outp(0x40, 0x00);
    outp(0x40, 0x00);
    (void)inp(0x61);
    (void)inp(0x61);
    (void)inp(0x61);

    initialize_benchmark_states(37);
    nearest_start = read_pit_count();
    mod_mix_all_asm(g_fused_output, BENCH_FRAMES,
                    (void __near *)g_fused_states, CHECK_CHANNELS,
                    (int16_t __near *)g_fused_mix, 0);
    nearest_end = read_pit_count();

    initialize_benchmark_states(37);
    interpolation_start = read_pit_count();
    mod_mix_all_asm(g_fused_output, BENCH_FRAMES,
                    (void __near *)g_fused_states, CHECK_CHANNELS,
                    (int16_t __near *)g_fused_mix, 1);
    interpolation_end = read_pit_count();

    initialize_benchmark_states(0);
    stationary_start = read_pit_count();
    mod_mix_all_asm(g_fused_output, BENCH_FRAMES,
                    (void __near *)g_fused_states, CHECK_CHANNELS,
                    (int16_t __near *)g_fused_mix, 1);
    stationary_end = read_pit_count();

    outp(0x43, 0x36);
    outp(0x40, 0x00);
    outp(0x40, 0x00);
    _enable();

    nearest_ticks = nearest_start - nearest_end;
    interpolation_ticks = interpolation_start - interpolation_end;
    stationary_ticks = stationary_start - stationary_end;
    percent = nearest_ticks
        ? ((uint32_t)interpolation_ticks * 100UL) / nearest_ticks
        : 0;
    stationary_percent = nearest_ticks
        ? ((uint32_t)stationary_ticks * 100UL) / nearest_ticks
        : 0;
    printf("TIMING: 4ch mono %u frames nearest=%u interp=%u (%lu%%) ",
           BENCH_FRAMES, nearest_ticks, interpolation_ticks, percent);
    printf("stationary=%u (%lu%%)\n",
           stationary_ticks, stationary_percent);
}

int main(void)
{
    initialize_tables();

    run_case("silence", 17, 0x0, 0, 0, 0);
    run_case("one nonloop tail", 3, 0x1, 0, 0, 0);
    run_case("one nonloop unrolled", 67, 0x1, 0, 0, 0);
    run_case("one looped", 67, 0x1, 1, 0, 0);
    run_case("four nonloop", 67, 0xF, 0, 0, 0);
    run_case("four looped clipping", 67, 0xF, 1, 0, 0);
    run_case("sparse active", 67, 0xA, 1, 0, 0);
    run_case("final ends early", 67, 0xF, 0, 1, 0);
    run_case("interpolation extremes", 67, 0xF, 1, 0, 1);
    run_exact_interpolation_case();
    run_recurrence_case("recurrence loop", 1, 3, 29, 17, 37, 67);
    run_recurrence_case("recurrence end", 0, 27, 29, 91, 173, 9);
    run_fused_recurrence_case("fused recurrence loop0", 1, 0);
    run_fused_recurrence_case("fused recurrence final end", 0, 1);
    benchmark_recurrence();

    printf("RESULT: %s (%d/%d)\n",
           g_failures ? "FAIL" : "PASS",
           g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}