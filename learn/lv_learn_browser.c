/* 章节式 LVGL 官方示例浏览器（800x480 深色）
 * 左边选章节，右边点条目，条目会直接跑那个 lv_example_xxx()；
 * 跑起来后左上角有个“返回”，回到菜单继续挑。
 */
#include "lv_learn_browser.h"
#include "lv_learn_index.h"
#include "lv_learn_src.h"

#define COL_BG      0x0e1013
#define COL_PANEL   0x181c22
#define COL_PANEL2  0x1f242c
#define COL_ACCENT  0x3478f6
#define COL_TEXT    0xe3e6ea
#define COL_DIM     0x8a919c

#define TOP_H       46
#define LEFT_W      226
#define ITEM_W      176
#define ITEM_H      62

static lv_obj_t * g_menu      = NULL;   /* 菜单根屏 */
static lv_obj_t * g_left      = NULL;   /* 左栏（章节按钮） */
static lv_obj_t * g_items     = NULL;   /* 右栏（条目按钮） */
static lv_obj_t * g_stage     = NULL;   /* 当前示例的屏 */
static lv_obj_t * g_src_screen = NULL;  /* 源码阅读屏 */
static lv_obj_t * g_src_prev   = NULL;  /* 关掉源码屏以后回到哪 */
static int        g_cur_ch    = -1;
static bool       g_in_example = false;

static lv_font_t * g_f_title = NULL;
static lv_font_t * g_f_item  = NULL;
static lv_font_t * g_f_small = NULL;
static bool        g_cjk     = false;

void lv_learn_browser_set_fonts(lv_font_t * title, lv_font_t * item, lv_font_t * small)
{
    g_f_title = title;
    g_f_item  = item;
    g_f_small = small;
}

void lv_learn_browser_set_cjk(bool on)
{
    g_cjk = on;
}

static lv_font_t * f_title(void) { return g_f_title ? g_f_title : &lv_font_montserrat_20; }
static lv_font_t * f_item(void)  { return g_f_item  ? g_f_item  : &lv_font_montserrat_16; }
static lv_font_t * f_small(void) { return g_f_small ? g_f_small : &lv_font_montserrat_14; }

static const char * chapter_name(const learn_chapter_t * ch)
{
    return (g_cjk && ch->name) ? ch->name : ch->name_ascii;
}

/* ------------------------------------------------------------------ */
/* 通用小工具                                                          */
/* ------------------------------------------------------------------ */
static void flat_style(lv_obj_t * obj, uint32_t bg, uint32_t border, int32_t radius)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(obj, border ? 1 : 0, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
}

static void no_pad(lv_obj_t * obj)
{
    lv_obj_set_style_pad_all(obj, 0, 0);
}

/* ------------------------------------------------------------------ */
/* 点击回调                                                            */
/* ------------------------------------------------------------------ */
static void chapter_cb(lv_event_t * e)
{
    int idx = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    lv_learn_browser_select_chapter(idx);
}

static void item_cb(lv_event_t * e)
{
    int idx = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    lv_learn_browser_run(idx);
}

static void back_cb(lv_event_t * e)
{
    (void)e;
    lv_learn_browser_back();
}

/* ------------------------------------------------------------------ */
/* 右侧条目                                                            */
/* ------------------------------------------------------------------ */
static void fill_items(int ch)
{
    const learn_chapter_t * chap = &lv_learn_chapters[ch];
    lv_obj_clean(g_items);

    char head[96];
    lv_snprintf(head, sizeof(head), "%s   %d 个示例", chapter_name(chap), (int)chap->count);
    lv_obj_t * h = lv_label_create(g_items);
    lv_label_set_text(h, head);
    lv_obj_set_style_text_color(h, lv_color_hex(COL_DIM), 0);
    lv_obj_set_style_text_font(h, f_small(), 0);
    lv_obj_set_width(h, LV_PCT(100));
    lv_obj_set_style_pad_bottom(h, 6, 0);

    int i;
    for(i = 0; i < (int)chap->count; i++) {
        const learn_example_t * ex = &lv_learn_examples[chap->first + i];

        lv_obj_t * btn = lv_button_create(g_items);
        lv_obj_set_size(btn, ITEM_W, ITEM_H);
        flat_style(btn, COL_PANEL2, 0x2c333d, 8);
        lv_obj_set_style_bg_color(btn, lv_color_hex(COL_ACCENT), LV_STATE_PRESSED);
        lv_obj_set_user_data(btn, (void *)(intptr_t)(chap->first + i));
        lv_obj_add_event_cb(btn, item_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t * l1 = lv_label_create(btn);
        lv_label_set_text(l1, ex->func + 11);      /* 去掉 "lv_example_" 前缀 */
        lv_obj_set_style_text_color(l1, lv_color_hex(COL_TEXT), 0);
        lv_obj_set_style_text_font(l1, f_item(), 0);
        lv_obj_align(l1, LV_ALIGN_TOP_LEFT, 4, 8);
        lv_label_set_long_mode(l1, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(l1, ITEM_W - 12);

        lv_obj_t * l2 = lv_label_create(btn);
        lv_label_set_text(l2, ex->dir);
        lv_obj_set_style_text_color(l2, lv_color_hex(COL_DIM), 0);
        lv_obj_set_style_text_font(l2, f_small(), 0);
        lv_obj_align(l2, LV_ALIGN_BOTTOM_LEFT, 4, -6);
        lv_label_set_long_mode(l2, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(l2, ITEM_W - 12);
    }

    /* 把左栏里当前章节高亮一下 */
    uint32_t n = lv_obj_get_child_count(g_left);
    uint32_t k;
    for(k = 0; k < n; k++) {
        lv_obj_t * b = lv_obj_get_child(g_left, k);
        if(!b) continue;
        int v = (int)(intptr_t)lv_obj_get_user_data(b);
        flat_style(b, (v == ch) ? COL_ACCENT : COL_PANEL, 0, 6);
    }
}

void lv_learn_browser_select_chapter(int ch)
{
    if(ch < 0 || ch >= lv_learn_chapter_count) return;
    g_cur_ch = ch;
    fill_items(ch);
}

/* ------------------------------------------------------------------ */
/* 源码阅读                                                            */
/* ------------------------------------------------------------------ */
static void src_close_cb(lv_event_t * e)
{
    (void)e;
    lv_learn_browser_close_source();
}

static void src_cb(lv_event_t * e)
{
    int idx = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    lv_learn_browser_show_source(idx);
}

void lv_learn_browser_show_source(int index)
{
    if(g_src_screen) return;

    const char * txt  = lv_learn_src_text(index);
    const char * path = lv_learn_src_path(index);

    g_src_prev   = lv_screen_active();
    g_src_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(g_src_screen, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(g_src_screen, LV_OPA_COVER, 0);
    lv_obj_remove_flag(g_src_screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_screen_load(g_src_screen);

    lv_obj_t * bar = lv_obj_create(g_src_screen);
    no_pad(bar);
    lv_obj_set_size(bar, LV_PCT(100), 34);
    lv_obj_set_pos(bar, 0, 0);
    flat_style(bar, COL_PANEL, 0, 0);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * close = lv_button_create(bar);
    lv_obj_set_size(close, 64, 26);
    lv_obj_align(close, LV_ALIGN_LEFT_MID, 4, 0);
    flat_style(close, COL_ACCENT, 0, 5);
    lv_obj_add_event_cb(close, src_close_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t * cl = lv_label_create(close);
    lv_label_set_text(cl, g_cjk ? "关闭" : "close");
    lv_obj_set_style_text_font(cl, f_small(), 0);
    lv_obj_center(cl);

    lv_obj_t * p = lv_label_create(bar);
    lv_label_set_text(p, path ? path : "");
    lv_obj_set_style_text_color(p, lv_color_hex(COL_DIM), 0);
    lv_obj_set_style_text_font(p, f_small(), 0);
    lv_obj_align(p, LV_ALIGN_LEFT_MID, 78, 0);
    lv_label_set_long_mode(p, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(p, 690);

    lv_obj_t * body = lv_obj_create(g_src_screen);
    lv_obj_set_size(body, LV_PCT(100), 480 - 34);
    lv_obj_set_pos(body, 0, 34);
    flat_style(body, COL_BG, 0, 0);
    lv_obj_set_style_pad_all(body, 8, 0);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_AUTO);

    lv_obj_t * code = lv_label_create(body);
    if(txt) {
        lv_label_set_text(code, txt);
    }
    else {
        lv_label_set_text(code, "这个条目没有内嵌源码（demo 整包在 lvgl/demos 下，\n"
                                "用编辑器打开看）。\n\n示例源码都在 lvgl/examples/ 里，\n"
                                "改完重新 build 就能在模拟器里看到效果。");
    }
    lv_obj_set_style_text_color(code, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(code, f_small(), 0);
    lv_label_set_long_mode(code, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(code, LV_PCT(100));
    lv_obj_set_style_text_line_space(code, 2, 0);
}

bool lv_learn_browser_in_source(void) { return g_src_screen != NULL; }

void lv_learn_browser_close_source(void)
{
    if(g_src_screen) {
        lv_obj_t * prev = g_src_prev;
        g_src_prev = NULL;
        if(prev) lv_screen_load(prev);          /* 先切走，再删，免得警告“删活动屏” */
        lv_obj_delete(g_src_screen);
        g_src_screen = NULL;
    }
}

/* ------------------------------------------------------------------ */
/* 建菜单                                                              */
/* ------------------------------------------------------------------ */
void lv_learn_browser_start(void)
{
    g_menu = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(g_menu, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(g_menu, LV_OPA_COVER, 0);
    lv_obj_remove_flag(g_menu, LV_OBJ_FLAG_SCROLLABLE);
    lv_screen_load(g_menu);

    /* 顶栏 */
    lv_obj_t * top = lv_obj_create(g_menu);
    no_pad(top);
    lv_obj_set_size(top, LV_PCT(100), TOP_H);
    lv_obj_set_pos(top, 0, 0);
    flat_style(top, COL_PANEL, 0, 0);
    lv_obj_remove_flag(top, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * title = lv_label_create(top);
    lv_label_set_text_fmt(title, "LVGL 9.5 官方示例   %d 个 / %d 章", lv_learn_example_count,
                          lv_learn_chapter_count);
    lv_obj_set_style_text_color(title, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(title, f_title(), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 14, 0);

    lv_obj_t * hint = lv_label_create(top);
    lv_label_set_text(hint, "左选章节   右点条目   左上角返回");
    lv_obj_set_style_text_color(hint, lv_color_hex(COL_DIM), 0);
    lv_obj_set_style_text_font(hint, f_small(), 0);
    lv_obj_align(hint, LV_ALIGN_RIGHT_MID, -14, 0);

    /* 左栏：章节列表 */
    g_left = lv_obj_create(g_menu);
    lv_obj_set_size(g_left, LEFT_W, 480 - TOP_H);
    lv_obj_set_pos(g_left, 0, TOP_H);
    flat_style(g_left, COL_PANEL, 0, 0);
    lv_obj_set_style_pad_all(g_left, 8, 0);
    lv_obj_set_flex_flow(g_left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_left, 4, 0);
    lv_obj_set_scroll_dir(g_left, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_left, LV_SCROLLBAR_MODE_AUTO);

    int i;
    for(i = 0; i < lv_learn_chapter_count; i++) {
        const learn_chapter_t * ch = &lv_learn_chapters[i];
        lv_obj_t * btn = lv_button_create(g_left);
        lv_obj_set_size(btn, LV_PCT(100), 32);
        flat_style(btn, COL_PANEL, 0, 6);
        lv_obj_set_style_bg_color(btn, lv_color_hex(COL_ACCENT), LV_STATE_PRESSED);
        lv_obj_set_user_data(btn, (void *)(intptr_t)i);
        lv_obj_add_event_cb(btn, chapter_cb, LV_EVENT_CLICKED, NULL);

        char txt[64];
        lv_snprintf(txt, sizeof(txt), "%s  (%d)", chapter_name(ch), (int)ch->count);
        lv_obj_t * lb = lv_label_create(btn);
        lv_label_set_text(lb, txt);
        lv_obj_set_style_text_color(lb, lv_color_hex(COL_TEXT), 0);
        lv_obj_set_style_text_font(lb, f_item(), 0);
        lv_obj_align(lb, LV_ALIGN_LEFT_MID, 4, 0);
        lv_label_set_long_mode(lb, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(lb, LEFT_W - 40);
    }

    /* 右栏：条目 */
    g_items = lv_obj_create(g_menu);
    lv_obj_set_size(g_items, 800 - LEFT_W, 480 - TOP_H);
    lv_obj_set_pos(g_items, LEFT_W, TOP_H);
    flat_style(g_items, COL_BG, 0, 0);
    lv_obj_set_style_pad_all(g_items, 12, 0);
    lv_obj_set_flex_flow(g_items, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(g_items, 8, 0);
    lv_obj_set_style_pad_column(g_items, 8, 0);
    lv_obj_set_scroll_dir(g_items, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_items, LV_SCROLLBAR_MODE_AUTO);

    lv_learn_browser_select_chapter(0);
}

/* ------------------------------------------------------------------ */
/* 跑示例 / 返回                                                       */
/* ------------------------------------------------------------------ */
void lv_learn_browser_run(int index)
{
    if(index < 0 || index >= lv_learn_example_count) return;

    g_stage = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(g_stage, lv_color_hex(0x101418), 0);
    lv_obj_set_style_bg_opa(g_stage, LV_OPA_COVER, 0);
    lv_screen_load(g_stage);
    g_in_example = true;

    lv_learn_call(index);

    /* 有些例子会自己换屏，所以“返回”挂在当前活动屏的最上层 */
    lv_obj_t * active = lv_screen_active();

    lv_obj_t * bar = lv_obj_create(active);
    no_pad(bar);
    lv_obj_set_size(bar, LV_PCT(100), 34);
    lv_obj_set_pos(bar, 0, 0);
    flat_style(bar, 0x000000, 0, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_60, 0);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * back = lv_button_create(bar);
    lv_obj_set_size(back, 64, 26);
    lv_obj_align(back, LV_ALIGN_LEFT_MID, 4, 0);
    flat_style(back, COL_ACCENT, 0, 5);
    lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t * bl = lv_label_create(back);
    lv_label_set_text(bl, g_cjk ? "返回" : "back");
    lv_obj_set_style_text_font(bl, f_small(), 0);
    lv_obj_center(bl);

    lv_obj_t * name = lv_label_create(bar);
    lv_label_set_text(name, lv_learn_examples[index].func);
    lv_obj_set_style_text_color(name, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(name, f_small(), 0);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 78, 0);

    /* 右侧“源码”：直接读 LVGL 官方这个例子的 .c 原文 */
    if(lv_learn_src_text(index)) {
        lv_obj_t * sb = lv_button_create(bar);
        lv_obj_set_size(sb, 60, 26);
        lv_obj_align(sb, LV_ALIGN_RIGHT_MID, -4, 0);
        flat_style(sb, COL_PANEL2, 0, 5);
        lv_obj_set_user_data(sb, (void *)(intptr_t)index);
        lv_obj_add_event_cb(sb, src_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_t * sl = lv_label_create(sb);
        lv_label_set_text(sl, g_cjk ? "源码" : "code");
        lv_obj_set_style_text_color(sl, lv_color_hex(COL_TEXT), 0);
        lv_obj_set_style_text_font(sl, f_small(), 0);
        lv_obj_center(sl);
    }
}

void lv_learn_browser_back(void)
{
    lv_obj_t * active = lv_screen_active();
    lv_screen_load(g_menu);
    if(active && active != g_menu) lv_obj_delete(active);
    if(g_stage && g_stage != active) lv_obj_delete(g_stage);
    g_stage = NULL;
    g_in_example = false;
}

lv_obj_t * lv_learn_browser_menu(void) { return g_menu; }
lv_obj_t * lv_learn_browser_left_panel(void) { return g_left; }
lv_obj_t * lv_learn_browser_items_panel(void) { return g_items; }
int lv_learn_browser_cur_chapter(void) { return g_cur_ch; }
bool lv_learn_browser_in_example(void) { return g_in_example; }

int lv_learn_browser_item_count(void)
{
    if(!g_items) return 0;
    uint32_t n = lv_obj_get_child_count(g_items);
    int cnt = 0;
    uint32_t i;
    for(i = 0; i < n; i++) {
        lv_obj_t * c = lv_obj_get_child(g_items, i);
        if(c && lv_obj_check_type(c, &lv_button_class)) cnt++;
    }
    return cnt;
}
