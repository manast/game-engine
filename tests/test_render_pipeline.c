/*
 * Render Pipeline Unit Tests
 * 
 * Tests the generic page-flip render pipeline module.
 */

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>

/* Mock the pageflip types for testing */
typedef struct {
    uint16_t vram_addr;
    uint16_t scratch_addr;
    uint8_t  bg_saved;
    uint8_t  reserved;
} retro_sprite_page_state_t;

typedef struct {
    uint16_t page_col[2];
    uint16_t page_width;
    uint16_t screen_stride;
    uint16_t buffer_rows;
    uint8_t  draw_page;
    uint8_t  show_page;
    int16_t  last_scroll_x[2];
    int16_t  last_scroll_y[2];
} retro_pageflip_t;

/* Mock pageflip functions */
static int g_mock_draw_page = 0;
static int16_t g_mock_scroll_x = 0, g_mock_scroll_y = 0;
static int g_flip_count = 0;

int retro_pageflip_get_draw_page(retro_pageflip_t *pf) {
    (void)pf;
    return g_mock_draw_page;
}

uint16_t retro_pageflip_calc_sprite_vram(retro_pageflip_t *pf, int page,
                                          int16_t screen_x, int16_t screen_y,
                                          int16_t scroll_x, int16_t scroll_y) {
    (void)pf;
    /* Simplified: just compute a predictable address */
    return (uint16_t)(page * 0x4000 + (scroll_y + screen_y) * 256 + (scroll_x + screen_x) / 4);
}

void retro_pageflip_get_page_scroll(retro_pageflip_t *pf, int page,
                                     int16_t *scroll_x, int16_t *scroll_y) {
    *scroll_x = pf->last_scroll_x[page];
    *scroll_y = pf->last_scroll_y[page];
}

void retro_pageflip_flip(retro_pageflip_t *pf, int16_t scroll_x, int16_t scroll_y) {
    (void)pf;
    g_mock_scroll_x = scroll_x;
    g_mock_scroll_y = scroll_y;
    g_mock_draw_page = 1 - g_mock_draw_page;  /* Toggle 0<->1 */
    g_flip_count++;
}

/* Mock the modex blit functions - just track calls */
static int g_restore_count = 0;
static int g_save_count = 0;
static uint16_t g_last_restore_vram = 0;
static uint16_t g_last_save_vram = 0;

void modex_restore_bg_aligned_strided(uint16_t screen, uint16_t scratch,
                                       uint16_t screen_stride, uint16_t scratch_stride) {
    (void)scratch; (void)screen_stride; (void)scratch_stride;
    g_restore_count++;
    g_last_restore_vram = screen;
}

void modex_save_bg_aligned_strided(uint16_t screen, uint16_t scratch,
                                    uint16_t screen_stride, uint16_t scratch_stride) {
    (void)scratch; (void)screen_stride; (void)scratch_stride;
    g_save_count++;
    g_last_save_vram = screen;
}

/* Now include the actual header (with mocked dependencies) */
/* We need to define these before including render_pipeline.h */
#define RENDER_PIPELINE_MAX_SPRITES 8
#define RENDER_PIPELINE_MAX_DRAWS 8

/* Inline the render_pipeline structure definitions */
typedef struct retro_render_pipeline_s retro_render_pipeline_t;
typedef void (*retro_sprite_draw_fn)(uint16_t vram_addr, void *user_data);
typedef void (*retro_tile_stream_fn)(int page,
                                      int16_t old_scroll_x, int16_t old_scroll_y,
                                      int16_t new_scroll_x, int16_t new_scroll_y,
                                      void *user_data);

typedef struct {
    retro_sprite_page_state_t page_state[2];
    uint8_t layer;
    uint8_t active;
} retro_render_sprite_t;

typedef struct {
    uint16_t sprite_idx;
    uint16_t vram_addr;
    retro_sprite_draw_fn draw_fn;
    void *user_data;
} retro_render_draw_cmd_t;

struct retro_render_pipeline_s {
    retro_pageflip_t *pageflip;
    uint16_t screen_stride;
    retro_render_sprite_t sprites[RENDER_PIPELINE_MAX_SPRITES];
    uint16_t sprite_count;
    retro_render_draw_cmd_t draw_queue[RENDER_PIPELINE_MAX_DRAWS];
    uint16_t draw_count;
    retro_tile_stream_fn tile_stream_fn;
    void *tile_stream_user_data;
    int16_t scroll_x;
    int16_t scroll_y;
    int render_page;
};

/* Function prototypes (matching the header) */
void retro_render_pipeline_init(retro_render_pipeline_t *rp,
                                 retro_pageflip_t *pageflip,
                                 uint16_t screen_stride);
int retro_render_pipeline_alloc_sprite(retro_render_pipeline_t *rp,
                                        uint16_t scratch_page0,
                                        uint16_t scratch_page1,
                                        uint8_t layer);
void retro_render_pipeline_free_sprite(retro_render_pipeline_t *rp, int slot);
retro_render_sprite_t *retro_render_pipeline_get_sprite(retro_render_pipeline_t *rp,
                                                         int slot);
void retro_render_pipeline_set_tile_streamer(retro_render_pipeline_t *rp,
                                              retro_tile_stream_fn fn,
                                              void *user_data);
void retro_render_pipeline_begin_frame(retro_render_pipeline_t *rp,
                                        int16_t scroll_x,
                                        int16_t scroll_y);
int retro_render_pipeline_queue_sprite(retro_render_pipeline_t *rp,
                                        int slot,
                                        int16_t screen_x,
                                        int16_t screen_y,
                                        retro_sprite_draw_fn draw_fn,
                                        void *user_data);
int retro_render_pipeline_queue_sprite_at(retro_render_pipeline_t *rp,
                                           int slot,
                                           uint16_t vram_addr,
                                           retro_sprite_draw_fn draw_fn,
                                           void *user_data);
void retro_render_pipeline_restore_all(retro_render_pipeline_t *rp);
void retro_render_pipeline_stream_tiles(retro_render_pipeline_t *rp);
void retro_render_pipeline_save_and_draw_all(retro_render_pipeline_t *rp);
void retro_render_pipeline_flip(retro_render_pipeline_t *rp);
void retro_render_pipeline_end_frame(retro_render_pipeline_t *rp);
int retro_render_pipeline_get_render_page(const retro_render_pipeline_t *rp);
uint16_t retro_render_pipeline_calc_vram(const retro_render_pipeline_t *rp,
                                          int16_t screen_x, int16_t screen_y);

/*============================================================================
 * Implementation (copied and adapted from render_pipeline.c)
 *============================================================================*/

static void insert_draw_cmd_sorted(retro_render_pipeline_t *rp,
                                    const retro_render_draw_cmd_t *cmd,
                                    uint8_t layer)
{
    int i;
    int insert_pos = rp->draw_count;
    
    for (i = 0; i < rp->draw_count; i++) {
        uint8_t existing_layer = rp->sprites[rp->draw_queue[i].sprite_idx].layer;
        if (layer < existing_layer) {
            insert_pos = i;
            break;
        }
    }
    
    for (i = rp->draw_count; i > insert_pos; i--) {
        rp->draw_queue[i] = rp->draw_queue[i - 1];
    }
    
    rp->draw_queue[insert_pos] = *cmd;
    rp->draw_count++;
}

void retro_render_pipeline_init(retro_render_pipeline_t *rp,
                                 retro_pageflip_t *pageflip,
                                 uint16_t screen_stride)
{
    memset(rp, 0, sizeof(*rp));
    rp->pageflip = pageflip;
    rp->screen_stride = screen_stride;
}

int retro_render_pipeline_alloc_sprite(retro_render_pipeline_t *rp,
                                        uint16_t scratch_page0,
                                        uint16_t scratch_page1,
                                        uint8_t layer)
{
    int i;
    for (i = 0; i < RENDER_PIPELINE_MAX_SPRITES; i++) {
        if (!rp->sprites[i].active) {
            rp->sprites[i].page_state[0].scratch_addr = scratch_page0;
            rp->sprites[i].page_state[0].bg_saved = 0;
            rp->sprites[i].page_state[1].scratch_addr = scratch_page1;
            rp->sprites[i].page_state[1].bg_saved = 0;
            rp->sprites[i].layer = layer;
            rp->sprites[i].active = 1;
            if (i >= rp->sprite_count) rp->sprite_count = i + 1;
            return i;
        }
    }
    return -1;
}

void retro_render_pipeline_free_sprite(retro_render_pipeline_t *rp, int slot)
{
    if (slot >= 0 && slot < RENDER_PIPELINE_MAX_SPRITES) {
        rp->sprites[slot].active = 0;
    }
}

retro_render_sprite_t *retro_render_pipeline_get_sprite(retro_render_pipeline_t *rp, int slot)
{
    if (slot >= 0 && slot < RENDER_PIPELINE_MAX_SPRITES && rp->sprites[slot].active) {
        return &rp->sprites[slot];
    }
    return NULL;
}

void retro_render_pipeline_set_tile_streamer(retro_render_pipeline_t *rp,
                                              retro_tile_stream_fn fn,
                                              void *user_data)
{
    rp->tile_stream_fn = fn;
    rp->tile_stream_user_data = user_data;
}

void retro_render_pipeline_begin_frame(retro_render_pipeline_t *rp,
                                        int16_t scroll_x, int16_t scroll_y)
{
    rp->scroll_x = scroll_x;
    rp->scroll_y = scroll_y;
    rp->render_page = retro_pageflip_get_draw_page(rp->pageflip);
    rp->draw_count = 0;
}

int retro_render_pipeline_queue_sprite_at(retro_render_pipeline_t *rp,
                                           int slot, uint16_t vram_addr,
                                           retro_sprite_draw_fn draw_fn, void *user_data)
{
    retro_render_draw_cmd_t cmd;
    if (slot < 0 || slot >= RENDER_PIPELINE_MAX_SPRITES || !rp->sprites[slot].active) {
        return -1;
    }
    if (rp->draw_count >= RENDER_PIPELINE_MAX_DRAWS) return -1;
    
    cmd.sprite_idx = (uint16_t)slot;
    cmd.vram_addr = vram_addr;
    cmd.draw_fn = draw_fn;
    cmd.user_data = user_data;
    insert_draw_cmd_sorted(rp, &cmd, rp->sprites[slot].layer);
    return 0;
}

int retro_render_pipeline_queue_sprite(retro_render_pipeline_t *rp,
                                        int slot, int16_t screen_x, int16_t screen_y,
                                        retro_sprite_draw_fn draw_fn, void *user_data)
{
    uint16_t vram_addr = retro_pageflip_calc_sprite_vram(rp->pageflip, rp->render_page,
                                                          screen_x, screen_y,
                                                          rp->scroll_x, rp->scroll_y);
    return retro_render_pipeline_queue_sprite_at(rp, slot, vram_addr, draw_fn, user_data);
}

void retro_render_pipeline_restore_all(retro_render_pipeline_t *rp)
{
    int i;
    int page = rp->render_page;
    for (i = rp->sprite_count - 1; i >= 0; i--) {
        retro_render_sprite_t *sprite = &rp->sprites[i];
        if (sprite->active && sprite->page_state[page].bg_saved) {
            modex_restore_bg_aligned_strided(
                sprite->page_state[page].vram_addr,
                sprite->page_state[page].scratch_addr,
                rp->screen_stride, rp->screen_stride);
            sprite->page_state[page].bg_saved = 0;
        }
    }
}

void retro_render_pipeline_stream_tiles(retro_render_pipeline_t *rp)
{
    int16_t last_scroll_x, last_scroll_y;
    if (!rp->tile_stream_fn) return;
    retro_pageflip_get_page_scroll(rp->pageflip, rp->render_page,
                                    &last_scroll_x, &last_scroll_y);
    if (rp->scroll_x != last_scroll_x || rp->scroll_y != last_scroll_y) {
        rp->tile_stream_fn(rp->render_page, last_scroll_x, last_scroll_y,
                           rp->scroll_x, rp->scroll_y, rp->tile_stream_user_data);
    }
}

void retro_render_pipeline_save_and_draw_all(retro_render_pipeline_t *rp)
{
    int i;
    int page = rp->render_page;
    for (i = 0; i < rp->draw_count; i++) {
        retro_render_draw_cmd_t *cmd = &rp->draw_queue[i];
        retro_render_sprite_t *sprite = &rp->sprites[cmd->sprite_idx];
        
        modex_save_bg_aligned_strided(cmd->vram_addr, sprite->page_state[page].scratch_addr,
                                       rp->screen_stride, rp->screen_stride);
        sprite->page_state[page].vram_addr = cmd->vram_addr;
        sprite->page_state[page].bg_saved = 1;
        
        if (cmd->draw_fn) {
            cmd->draw_fn(cmd->vram_addr, cmd->user_data);
        }
    }
}

void retro_render_pipeline_flip(retro_render_pipeline_t *rp)
{
    retro_pageflip_flip(rp->pageflip, rp->scroll_x, rp->scroll_y);
}

void retro_render_pipeline_end_frame(retro_render_pipeline_t *rp)
{
    retro_render_pipeline_restore_all(rp);
    retro_render_pipeline_stream_tiles(rp);
    retro_render_pipeline_save_and_draw_all(rp);
    retro_render_pipeline_flip(rp);
}

int retro_render_pipeline_get_render_page(const retro_render_pipeline_t *rp)
{
    return rp->render_page;
}

uint16_t retro_render_pipeline_calc_vram(const retro_render_pipeline_t *rp,
                                          int16_t screen_x, int16_t screen_y)
{
    return retro_pageflip_calc_sprite_vram(rp->pageflip, rp->render_page,
                                            screen_x, screen_y,
                                            rp->scroll_x, rp->scroll_y);
}

/*============================================================================
 * Test Helpers
 *============================================================================*/

static int g_tests_passed = 0;
static int g_tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  %s... ", #name); \
    test_##name(); \
    printf("PASS\n"); \
    g_tests_passed++; \
} while(0)

#define ASSERT_EQ(a, b) do { \
    if ((a) != (b)) { \
        printf("FAIL at line %d: %d != %d\n", __LINE__, (int)(a), (int)(b)); \
        g_tests_failed++; \
        return; \
    } \
} while(0)

#define ASSERT_TRUE(x) ASSERT_EQ(!!(x), 1)
#define ASSERT_FALSE(x) ASSERT_EQ(!!(x), 0)
#define ASSERT_NULL(x) do { if ((x) != NULL) { printf("FAIL at line %d: expected NULL\n", __LINE__); g_tests_failed++; return; } } while(0)
#define ASSERT_NOT_NULL(x) do { if ((x) == NULL) { printf("FAIL at line %d: unexpected NULL\n", __LINE__); g_tests_failed++; return; } } while(0)

static void reset_mocks(void) {
    g_mock_draw_page = 0;
    g_mock_scroll_x = 0;
    g_mock_scroll_y = 0;
    g_flip_count = 0;
    g_restore_count = 0;
    g_save_count = 0;
    g_last_restore_vram = 0;
    g_last_save_vram = 0;
}

/*============================================================================
 * Tests
 *============================================================================*/

TEST(init_clears_state)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    
    reset_mocks();
    retro_render_pipeline_init(&rp, &pf, 256);
    
    ASSERT_EQ(rp.pageflip, &pf);
    ASSERT_EQ(rp.screen_stride, 256);
    ASSERT_EQ(rp.sprite_count, 0);
    ASSERT_EQ(rp.draw_count, 0);
    ASSERT_NULL(rp.tile_stream_fn);
}

TEST(alloc_sprite_returns_slot)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    int slot;
    
    reset_mocks();
    retro_render_pipeline_init(&rp, &pf, 256);
    
    slot = retro_render_pipeline_alloc_sprite(&rp, 0x1000, 0x2000, 5);
    ASSERT_EQ(slot, 0);
    ASSERT_EQ(rp.sprite_count, 1);
    ASSERT_TRUE(rp.sprites[0].active);
    ASSERT_EQ(rp.sprites[0].layer, 5);
    ASSERT_EQ(rp.sprites[0].page_state[0].scratch_addr, 0x1000);
    ASSERT_EQ(rp.sprites[0].page_state[1].scratch_addr, 0x2000);
}

TEST(alloc_multiple_sprites)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    int s0, s1, s2;
    
    reset_mocks();
    retro_render_pipeline_init(&rp, &pf, 256);
    
    s0 = retro_render_pipeline_alloc_sprite(&rp, 0x1000, 0x2000, 0);
    s1 = retro_render_pipeline_alloc_sprite(&rp, 0x1100, 0x2100, 5);
    s2 = retro_render_pipeline_alloc_sprite(&rp, 0x1200, 0x2200, 10);
    
    ASSERT_EQ(s0, 0);
    ASSERT_EQ(s1, 1);
    ASSERT_EQ(s2, 2);
    ASSERT_EQ(rp.sprite_count, 3);
}

TEST(free_sprite_allows_reuse)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    int s0, s1, s2;
    
    reset_mocks();
    retro_render_pipeline_init(&rp, &pf, 256);
    
    s0 = retro_render_pipeline_alloc_sprite(&rp, 0x1000, 0x2000, 0);
    s1 = retro_render_pipeline_alloc_sprite(&rp, 0x1100, 0x2100, 5);
    
    retro_render_pipeline_free_sprite(&rp, s0);
    ASSERT_FALSE(rp.sprites[s0].active);
    
    /* Allocate should reuse slot 0 */
    s2 = retro_render_pipeline_alloc_sprite(&rp, 0x1200, 0x2200, 10);
    ASSERT_EQ(s2, 0);
}

TEST(get_sprite_returns_data)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    int slot;
    retro_render_sprite_t *sprite;
    
    reset_mocks();
    retro_render_pipeline_init(&rp, &pf, 256);
    slot = retro_render_pipeline_alloc_sprite(&rp, 0x1000, 0x2000, 5);
    
    sprite = retro_render_pipeline_get_sprite(&rp, slot);
    ASSERT_NOT_NULL(sprite);
    ASSERT_EQ(sprite->layer, 5);
    
    /* Invalid slot returns NULL */
    ASSERT_NULL(retro_render_pipeline_get_sprite(&rp, -1));
    ASSERT_NULL(retro_render_pipeline_get_sprite(&rp, 99));
}

TEST(begin_frame_sets_state)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    
    reset_mocks();
    g_mock_draw_page = 1;
    retro_render_pipeline_init(&rp, &pf, 256);
    
    retro_render_pipeline_begin_frame(&rp, 100, 200);
    
    ASSERT_EQ(rp.scroll_x, 100);
    ASSERT_EQ(rp.scroll_y, 200);
    ASSERT_EQ(rp.render_page, 1);
    ASSERT_EQ(rp.draw_count, 0);
}

/* Draw callback for testing */
static int g_draw_call_count = 0;
static uint16_t g_draw_vram_addrs[8];

static void test_draw_fn(uint16_t vram_addr, void *user_data) {
    (void)user_data;
    if (g_draw_call_count < 8) {
        g_draw_vram_addrs[g_draw_call_count] = vram_addr;
    }
    g_draw_call_count++;
}

TEST(queue_sprite_adds_to_queue)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    int slot, result;
    
    reset_mocks();
    retro_render_pipeline_init(&rp, &pf, 256);
    slot = retro_render_pipeline_alloc_sprite(&rp, 0x1000, 0x2000, 5);
    retro_render_pipeline_begin_frame(&rp, 0, 0);
    
    result = retro_render_pipeline_queue_sprite(&rp, slot, 100, 50, test_draw_fn, NULL);
    ASSERT_EQ(result, 0);
    ASSERT_EQ(rp.draw_count, 1);
    ASSERT_EQ(rp.draw_queue[0].sprite_idx, slot);
}

TEST(queue_maintains_layer_order)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    int layer_low, layer_mid, layer_high;
    
    reset_mocks();
    retro_render_pipeline_init(&rp, &pf, 256);
    
    /* Allocate with different layers */
    layer_high = retro_render_pipeline_alloc_sprite(&rp, 0x1000, 0x2000, 100);
    layer_low = retro_render_pipeline_alloc_sprite(&rp, 0x1100, 0x2100, 10);
    layer_mid = retro_render_pipeline_alloc_sprite(&rp, 0x1200, 0x2200, 50);
    
    retro_render_pipeline_begin_frame(&rp, 0, 0);
    
    /* Queue in wrong order */
    retro_render_pipeline_queue_sprite_at(&rp, layer_high, 0x3000, test_draw_fn, NULL);
    retro_render_pipeline_queue_sprite_at(&rp, layer_low, 0x3100, test_draw_fn, NULL);
    retro_render_pipeline_queue_sprite_at(&rp, layer_mid, 0x3200, test_draw_fn, NULL);
    
    ASSERT_EQ(rp.draw_count, 3);
    /* Should be sorted: low(10), mid(50), high(100) */
    ASSERT_EQ(rp.draw_queue[0].sprite_idx, layer_low);
    ASSERT_EQ(rp.draw_queue[1].sprite_idx, layer_mid);
    ASSERT_EQ(rp.draw_queue[2].sprite_idx, layer_high);
}

/* Tile stream callback for testing */
static int g_stream_call_count = 0;
static int16_t g_stream_old_x, g_stream_old_y, g_stream_new_x, g_stream_new_y;

static void test_tile_stream(int page, int16_t old_x, int16_t old_y,
                              int16_t new_x, int16_t new_y, void *user_data) {
    (void)page; (void)user_data;
    g_stream_call_count++;
    g_stream_old_x = old_x; g_stream_old_y = old_y;
    g_stream_new_x = new_x; g_stream_new_y = new_y;
}

TEST(stream_tiles_called_on_scroll_change)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    
    reset_mocks();
    g_stream_call_count = 0;
    
    pf.last_scroll_x[0] = 0;
    pf.last_scroll_y[0] = 100;
    
    retro_render_pipeline_init(&rp, &pf, 256);
    retro_render_pipeline_set_tile_streamer(&rp, test_tile_stream, NULL);
    retro_render_pipeline_begin_frame(&rp, 0, 110);  /* Y changed */
    
    retro_render_pipeline_stream_tiles(&rp);
    
    ASSERT_EQ(g_stream_call_count, 1);
    ASSERT_EQ(g_stream_old_y, 100);
    ASSERT_EQ(g_stream_new_y, 110);
}

TEST(stream_tiles_not_called_when_unchanged)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    
    reset_mocks();
    g_stream_call_count = 0;
    
    pf.last_scroll_x[0] = 50;
    pf.last_scroll_y[0] = 100;
    
    retro_render_pipeline_init(&rp, &pf, 256);
    retro_render_pipeline_set_tile_streamer(&rp, test_tile_stream, NULL);
    retro_render_pipeline_begin_frame(&rp, 50, 100);  /* No change */
    
    retro_render_pipeline_stream_tiles(&rp);
    
    ASSERT_EQ(g_stream_call_count, 0);
}

TEST(save_and_draw_marks_bg_saved)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    int slot;
    retro_render_sprite_t *sprite;
    
    reset_mocks();
    g_draw_call_count = 0;
    
    retro_render_pipeline_init(&rp, &pf, 256);
    slot = retro_render_pipeline_alloc_sprite(&rp, 0x1000, 0x2000, 5);
    retro_render_pipeline_begin_frame(&rp, 0, 0);
    retro_render_pipeline_queue_sprite_at(&rp, slot, 0x5000, test_draw_fn, NULL);
    
    retro_render_pipeline_save_and_draw_all(&rp);
    
    sprite = retro_render_pipeline_get_sprite(&rp, slot);
    ASSERT_TRUE(sprite->page_state[0].bg_saved);
    ASSERT_EQ(sprite->page_state[0].vram_addr, 0x5000);
    ASSERT_EQ(g_save_count, 1);
    ASSERT_EQ(g_draw_call_count, 1);
}

TEST(restore_all_clears_bg_saved)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    int slot;
    retro_render_sprite_t *sprite;
    
    reset_mocks();
    
    retro_render_pipeline_init(&rp, &pf, 256);
    slot = retro_render_pipeline_alloc_sprite(&rp, 0x1000, 0x2000, 5);
    
    /* Simulate previous frame saved background */
    rp.sprites[slot].page_state[0].bg_saved = 1;
    rp.sprites[slot].page_state[0].vram_addr = 0x5000;
    
    retro_render_pipeline_begin_frame(&rp, 0, 0);
    retro_render_pipeline_restore_all(&rp);
    
    sprite = retro_render_pipeline_get_sprite(&rp, slot);
    ASSERT_FALSE(sprite->page_state[0].bg_saved);
    ASSERT_EQ(g_restore_count, 1);
    ASSERT_EQ(g_last_restore_vram, 0x5000);
}

TEST(end_frame_executes_full_pipeline)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    int slot;
    
    reset_mocks();
    g_draw_call_count = 0;
    g_stream_call_count = 0;
    
    pf.last_scroll_y[0] = 100;
    
    retro_render_pipeline_init(&rp, &pf, 256);
    retro_render_pipeline_set_tile_streamer(&rp, test_tile_stream, NULL);
    slot = retro_render_pipeline_alloc_sprite(&rp, 0x1000, 0x2000, 5);
    
    /* Simulate previous saved bg */
    rp.sprites[slot].page_state[0].bg_saved = 1;
    rp.sprites[slot].page_state[0].vram_addr = 0x4000;
    
    retro_render_pipeline_begin_frame(&rp, 0, 110);  /* Scroll changed */
    retro_render_pipeline_queue_sprite_at(&rp, slot, 0x5000, test_draw_fn, NULL);
    
    retro_render_pipeline_end_frame(&rp);
    
    /* Verify full pipeline executed */
    ASSERT_EQ(g_restore_count, 1);      /* 1. RESTORE */
    ASSERT_EQ(g_stream_call_count, 1);  /* 2. STREAM */
    ASSERT_EQ(g_save_count, 1);         /* 3. SAVE */
    ASSERT_EQ(g_draw_call_count, 1);    /* 4. DRAW */
    ASSERT_EQ(g_flip_count, 1);         /* 5. FLIP */
}

TEST(flip_toggles_page)
{
    retro_render_pipeline_t rp;
    retro_pageflip_t pf = {0};
    
    reset_mocks();
    g_mock_draw_page = 0;
    
    retro_render_pipeline_init(&rp, &pf, 256);
    retro_render_pipeline_begin_frame(&rp, 10, 20);
    retro_render_pipeline_flip(&rp);
    
    ASSERT_EQ(g_mock_draw_page, 1);  /* Toggled to page 1 */
    ASSERT_EQ(g_mock_scroll_x, 10);
    ASSERT_EQ(g_mock_scroll_y, 20);
}

/*============================================================================
 * Main
 *============================================================================*/

int main(void)
{
    printf("Render Pipeline Tests\n");
    printf("=====================\n\n");
    
    printf("Initialization:\n");
    RUN_TEST(init_clears_state);
    
    printf("\nSprite Management:\n");
    RUN_TEST(alloc_sprite_returns_slot);
    RUN_TEST(alloc_multiple_sprites);
    RUN_TEST(free_sprite_allows_reuse);
    RUN_TEST(get_sprite_returns_data);
    
    printf("\nFrame Management:\n");
    RUN_TEST(begin_frame_sets_state);
    RUN_TEST(queue_sprite_adds_to_queue);
    RUN_TEST(queue_maintains_layer_order);
    
    printf("\nTile Streaming:\n");
    RUN_TEST(stream_tiles_called_on_scroll_change);
    RUN_TEST(stream_tiles_not_called_when_unchanged);
    
    printf("\nPipeline Execution:\n");
    RUN_TEST(save_and_draw_marks_bg_saved);
    RUN_TEST(restore_all_clears_bg_saved);
    RUN_TEST(end_frame_executes_full_pipeline);
    RUN_TEST(flip_toggles_page);
    
    printf("\n=====================\n");
    printf("Tests passed: %d\n", g_tests_passed);
    printf("Tests failed: %d\n", g_tests_failed);
    
    return g_tests_failed > 0 ? 1 : 0;
}
