#ifndef LV_LEARN_BROWSER_H
#define LV_LEARN_BROWSER_H

#include <stdbool.h>
#include "lvgl/lvgl.h"

/* 起一个章节浏览器（800x480 的菜单界面） */
void lv_learn_browser_start(void);

/* 字体：没传就用 LVGL 内置 montserrat。cjk=false 时章节名用英文备选名 */
void lv_learn_browser_set_fonts(lv_font_t * title, lv_font_t * item, lv_font_t * small);
void lv_learn_browser_set_cjk(bool on);

/* 切到第 ch 章（把右侧条目刷出来） */
void lv_learn_browser_select_chapter(int ch);
/* 直接跑第 index 个示例，并挂一个“返回”按钮 */
void lv_learn_browser_run(int index);
/* 从示例回到菜单 */
void lv_learn_browser_back(void);

/* 打开第 index 个示例的内嵌源码（阅读屏，左上角“关闭”回原处） */
void lv_learn_browser_show_source(int index);
void lv_learn_browser_close_source(void);
bool lv_learn_browser_in_source(void);

/* 自检用：菜单根屏、当前章、右侧条目容器、条目按钮数 */
lv_obj_t * lv_learn_browser_menu(void);
int lv_learn_browser_cur_chapter(void);
int lv_learn_browser_item_count(void);
bool lv_learn_browser_in_example(void);
/* 自检用：左栏（章节按钮容器）、右栏（条目容器） */
lv_obj_t * lv_learn_browser_left_panel(void);
lv_obj_t * lv_learn_browser_items_panel(void);

#endif
