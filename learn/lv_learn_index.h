/* 自动生成，别手改：python tools\gen_learn_index.py */
#ifndef LV_LEARN_INDEX_H
#define LV_LEARN_INDEX_H

#include <stdint.h>

typedef struct {
    const char * func;   /* 示例函数名，如 lv_example_arc_1 */
    const char * dir;    /* 源码目录（相对 lvgl/examples） */
    const char * file;   /* 建议打开的源文件名 */
} learn_example_t;

typedef struct {
    const char * name;       /* 中文章节名，如 "控件·arc" */
    const char * name_ascii; /* 没中文字体时的备选，如 "widgets/arc" */
    uint16_t first;          /* 本章第一条在 lv_learn_examples 里的下标 */
    uint16_t count;
} learn_chapter_t;

extern const learn_example_t lv_learn_examples[];
extern const int lv_learn_example_count;
extern const learn_chapter_t lv_learn_chapters[];
extern const int lv_learn_chapter_count;

/* 按索引真正调一次那个示例（内部是函数指针表） */
void lv_learn_call(int index);
/* 按函数名找下标，找不到返回 -1 */
int lv_learn_find(const char * func);

#endif
