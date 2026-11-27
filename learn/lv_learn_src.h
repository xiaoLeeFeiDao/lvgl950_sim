/* 自动生成，别手改：python tools\gen_learn_index.py */
#ifndef LV_LEARN_SRC_H
#define LV_LEARN_SRC_H

/* 第 index 个示例的源码正文；没有的话返回 NULL */
const char * lv_learn_src_text(int index);
/* 第 index 个示例的源码路径（相对工程根），方便去编辑器对照 */
const char * lv_learn_src_path(int index);
/* 一共嵌了多少份源文件 */
int lv_learn_src_file_count(void);

#endif
