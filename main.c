/* LVGL 9.5 学习模拟器（Windows + SDL2）
 *
 *   main.exe                       -> 章节式官方示例浏览器（800x480）
 *   main.exe selftest              -> 自检：章节/条目数、跑一个例子再返回，跑完退出
 *   main.exe shot [名字]           -> 截图到 learn\doc\learn_shot.bmp（可指定示例名）
 *   main.exe widgets|music|...     -> 直接开官方 demo
 *   main.exe lv_example_xxx        -> 直接跑某一个示例
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <windows.h>

#include "lvgl/lvgl.h"
#include "learn/lv_learn_browser.h"
#include "learn/lv_learn_index.h"
#include "learn/lv_learn_src.h"

#if LV_USE_DEMO_WIDGETS
    #include "lvgl/demos/lv_demos.h"
#endif

static lv_display_t * g_disp = NULL;
static lv_font_t * g_font_title = NULL;
static lv_font_t * g_font_item  = NULL;
static lv_font_t * g_font_small = NULL;
static bool g_cjk = false;

/* 系统里找一个带中文的 ttf，整包读进内存（只读一份，三个字号共用）
 * 不用 lv_fs，也就没有盘符/相对路径那堆坑 */
static void * g_ttf = NULL;
static size_t g_ttf_size = 0;

/* ---------------------------------------------------------------- */
/* 黑匣子：崩了就写一份 crash_时间.txt（异常码 + 调用栈偏移）           */
/* ---------------------------------------------------------------- */
static void image_range(void ** base, size_t * size)
{
    HMODULE h = GetModuleHandleA(NULL);
    *base = (void *)h;
    *size = 0;
    if(h) {
        IMAGE_DOS_HEADER * dos = (IMAGE_DOS_HEADER *)h;
        IMAGE_NT_HEADERS * nt = (IMAGE_NT_HEADERS *)((char *)h + dos->e_lfanew);
        *size = (size_t)nt->OptionalHeader.SizeOfImage;
    }
}

static void module_of(void * addr, char * buf, size_t n, unsigned long long * off)
{
    HMODULE h = NULL;
    *off = (unsigned long long)(uintptr_t)addr;
    if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                          GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)addr, &h) && h) {
        char path[MAX_PATH];
        GetModuleFileNameA(h, path, sizeof(path));
        const char * p = strrchr(path, '\\');
        snprintf(buf, n, "%s", p ? p + 1 : path);
        *off = (unsigned long long)((char *)addr - (char *)h);   /* 相对该模块自己的基址 */
    }
    else {
        snprintf(buf, n, "?");
    }
}

static const char * exception_name(unsigned long c)
{
    switch(c) {
        case 0xC0000005: return "访问越界（空指针 / 野指针 / 已释放对象）";
        case 0xC00000FD: return "栈溢出（递归太深 / 大数组放栈上）";
        case 0xC000001D: return "非法指令（编译产物和 CPU 不匹配）";
        case 0xC0000409: return "栈保护触发（缓冲区写爆了）";
        case 0xC0000374: return "堆被写坏（重复 free / 越界写）";
        case 0x80000003: return "断点指令（INT3）";
        case 0xC0000094: return "整数除零";
        case 0xC000008C: return "数组越界（/GS 或 C++ 边界检查）";
        default:         return "其它异常";
    }
}

static LONG WINAPI crash_filter(EXCEPTION_POINTERS * ep)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    char name[64];
    snprintf(name, sizeof(name), "crash_%04d%02d%02d_%02d%02d%02d.txt",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    FILE * f = fopen(name, "w");
    if(!f) return EXCEPTION_EXECUTE_HANDLER;

    void * base;
    size_t size;
    image_range(&base, &size);
    unsigned long code = ep->ExceptionRecord->ExceptionCode;
    void * addr = ep->ExceptionRecord->ExceptionAddress;
    unsigned long long off = (unsigned long long)((char *)addr - (char *)base);

    fprintf(f, "LVGL 9.5 模拟器 —— 崩溃现场\n");
    fprintf(f, "时间      : %04d-%02d-%02d %02d:%02d:%02d\n",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    fprintf(f, "异常码    : 0x%08lX  %s\n", code, exception_name(code));
    fprintf(f, "出错地址  : %p  (= image+0x%llX)\n", addr, off);
    fprintf(f, "镜像      : %p  大小 0x%zX\n", base, size);
    if(code == 0xC0000005 && ep->ExceptionRecord->NumberParameters >= 2) {
        fprintf(f, "访问类型  : %s\n", ep->ExceptionRecord->ExceptionInformation[0] ? "写" : "读");
        fprintf(f, "访问地址  : %p\n", (void *)ep->ExceptionRecord->ExceptionInformation[1]);
    }
    fprintf(f, "\n调用栈（[00] 通常就是出事的那一行）：\n");

    void * frames[64];
    USHORT n = CaptureStackBackTrace(0, 64, frames, NULL);
    USHORT i;
    for(i = 0; i < n; i++) {
        char m[128];
        unsigned long long rel = 0;
        module_of(frames[i], m, sizeof(m), &rel);
        fprintf(f, "  [%02u] %p  %s+0x%llX\n", i, frames[i], m, rel);
    }
    fprintf(f, "\n怎么还原到函数和行：\n");
    fprintf(f, "  llvm-symbolizer --obj=bin\\main_dbg.exe --relative-address 0x<上面的偏移>\n");
    fprintf(f, "（要准确的函数名，请用 <<< bin\\main_dbg.exe >>> 对应的那份 crash 文件）\n");

    fclose(f);
    fprintf(stderr, "\n[crash] 已写出 %s\n", name);
    return EXCEPTION_EXECUTE_HANDLER;
}

static bool load_ttf(const char * path)
{
    FILE * f = fopen(path, "rb");
    if(!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if(sz <= 0) { fclose(f); return false; }
    g_ttf = malloc((size_t)sz);
    if(!g_ttf) { fclose(f); return false; }
    if(fread(g_ttf, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(g_ttf); g_ttf = NULL; return false; }
    fclose(f);
    g_ttf_size = (size_t)sz;
    return true;
}

static void init_fonts(void)
{
    static const char * candidates[] = {
        "assets/simhei.ttf",                 /* 工程自带（推荐） */
        "assets\\simhei.ttf",
        "C:\\Windows\\Fonts\\simhei.ttf",     /* 系统黑体 */
        "C:\\Windows\\Fonts\\Deng.ttf",
        NULL
    };
    int i;
    for(i = 0; candidates[i]; i++) {
        if(!load_ttf(candidates[i])) continue;
        g_font_title = lv_tiny_ttf_create_data(g_ttf, g_ttf_size, 20);
        g_font_item  = lv_tiny_ttf_create_data(g_ttf, g_ttf_size, 16);
        g_font_small = lv_tiny_ttf_create_data(g_ttf, g_ttf_size, 13);
        printf("[font] %s (%ld KB) -> title=%p item=%p small=%p\n", candidates[i],
               (long)(g_ttf_size / 1024), (void *)g_font_title, (void *)g_font_item, (void *)g_font_small);
        if(g_font_title && g_font_item && g_font_small) {
            g_cjk = true;
            break;
        }
    }
    if(!g_cjk) printf("[font] 没找到中文字体，退回 montserrat + 英文标签\n");
    lv_learn_browser_set_fonts(g_font_title, g_font_item, g_font_small);
    lv_learn_browser_set_cjk(g_cjk);
}

static void init_display(int w, int h, const char * title)
{
    g_disp = lv_sdl_window_create(w, h);
    lv_sdl_window_set_title(g_disp, title);
    lv_sdl_mouse_create();
    lv_sdl_mousewheel_create();
    lv_sdl_keyboard_create();
}

/* ---------------------------------------------------------------- */
/* 截屏 -> 24bit BMP（自检/出图用，不依赖系统截屏工具）                */
/* ---------------------------------------------------------------- */
static int write_bmp(const char * path, lv_draw_buf_t * buf)
{
    uint32_t w = buf->header.w, h = buf->header.h;
    uint32_t stride = buf->header.stride;
    uint32_t row = ((w * 3 + 3) / 4) * 4;
    uint32_t img = row * h, file = 54 + img;
    uint8_t * data = (uint8_t *)buf->data;
    uint8_t * out = (uint8_t *)malloc(img);
    if(!out) return -1;

    memset(out, 0, img);
    uint32_t y, x;
    for(y = 0; y < h; y++) {
        const uint8_t * src = data + (h - 1 - y) * stride;   /* BMP 是自下而上 */
        uint8_t * dst = out + y * row;
        for(x = 0; x < w; x++) {
            dst[x * 3 + 0] = src[x * 4 + 0];   /* B */
            dst[x * 3 + 1] = src[x * 4 + 1];   /* G */
            dst[x * 3 + 2] = src[x * 4 + 2];   /* R */
        }
    }

    uint8_t hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    *(uint32_t *)(hdr + 2)  = file;
    *(uint32_t *)(hdr + 10) = 54;
    *(uint32_t *)(hdr + 14) = 40;
    *(int32_t *)(hdr + 18)  = (int32_t)w;
    *(int32_t *)(hdr + 22)  = (int32_t)h;
    *(uint16_t *)(hdr + 26) = 1;
    *(uint16_t *)(hdr + 28) = 24;
    *(uint32_t *)(hdr + 34) = img;
    *(int32_t *)(hdr + 38)  = 2835;
    *(int32_t *)(hdr + 42)  = 2835;

    FILE * f = fopen(path, "wb");
    if(!f) { free(out); return -1; }
    fwrite(hdr, 1, 54, f);
    fwrite(out, 1, img, f);
    fclose(f);
    free(out);
    return 0;
}

static int shot(const char * out, const char * what)
{
    if(what && !strncmp(what, "ch:", 3)) {
        int ch = atoi(what + 3);
        lv_learn_browser_start();
        lv_learn_browser_select_chapter(ch);
    }
    else if(what && !strncmp(what, "src:", 4)) {
        int idx = lv_learn_find(what + 4);
        if(idx < 0) { printf("[shot] 找不到示例: %s\n", what + 4); return 2; }
        lv_learn_browser_start();
        lv_learn_browser_run(idx);
        lv_learn_browser_show_source(idx);
    }
    else if(what && what[0]) {
        int idx = lv_learn_find(what);
        if(idx < 0) { printf("[shot] 找不到示例: %s\n", what); return 2; }
        lv_learn_browser_run(idx);
    }
    else {
        lv_learn_browser_start();
    }
    lv_refr_now(NULL);
    lv_timer_handler();
    lv_refr_now(NULL);

    lv_draw_buf_t * buf = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_ARGB8888);
    if(!buf) { printf("[shot] snapshot 失败\n"); return 2; }
    int r = write_bmp(out, buf);
    lv_draw_buf_destroy(buf);
    printf("[shot] %s %s (%ux%u)\n", r == 0 ? "saved" : "failed", out, 800, 480);
    return r == 0 ? 0 : 2;
}

/* ---------------------------------------------------------------- */
/* 自检                                                              */
/* ---------------------------------------------------------------- */
static int selftest(void)
{
    int fail = 0;
    lv_learn_browser_start();

    int nch = lv_learn_chapter_count;
    int chap_btns = 0;
    lv_obj_t * menu = lv_learn_browser_menu();
    uint32_t n = lv_obj_get_child_count(menu);
    uint32_t i;
    for(i = 0; i < n; i++) {
        lv_obj_t * c = lv_obj_get_child(menu, i);
        if(!c) continue;
        chap_btns += (int)lv_obj_get_child_count(c);
    }
    printf("[selftest] examples=%d chapters=%d\n", lv_learn_example_count, nch);

    int ch;
    for(ch = 0; ch < nch; ch++) {
        lv_learn_browser_select_chapter(ch);
        int got = lv_learn_browser_item_count();
        int want = (int)lv_learn_chapters[ch].count;
        if(got != want) {
            printf("[selftest] chapter %d '%s' item=%d want=%d\n", ch, lv_learn_chapters[ch].name, got, want);
            fail++;
        }
    }
    printf("[selftest] checked %d chapters, mismatch=%d\n", nch, fail);
    (void)chap_btns;

    /* 跑第一个例子，再返回 */
    lv_learn_browser_run(0);
    printf("[selftest] ran %s, in_example=%d\n", lv_learn_examples[0].func, (int)lv_learn_browser_in_example());
    if(!lv_learn_browser_in_example()) fail++;

    lv_learn_browser_back();
    printf("[selftest] after back: active==menu? %d in_example=%d\n",
           (int)(lv_screen_active() == lv_learn_browser_menu()), (int)lv_learn_browser_in_example());
    if(lv_screen_active() != lv_learn_browser_menu()) fail++;

    /* 模拟真实点击：点左栏第 3 章，再点右栏第一个条目 */
    int tch = 3;
    lv_obj_t * b = lv_obj_get_child(lv_learn_browser_left_panel(), tch);
    if(b) {
        lv_obj_send_event(b, LV_EVENT_CLICKED, NULL);
        int got = lv_learn_browser_item_count();
        printf("[selftest] click chapter %d -> cur=%d items=%d want=%d\n", tch,
               lv_learn_browser_cur_chapter(), got, (int)lv_learn_chapters[tch].count);
        if(lv_learn_browser_cur_chapter() != tch || got != (int)lv_learn_chapters[tch].count) fail++;
    }

    lv_obj_t * items = lv_learn_browser_items_panel();
    uint32_t k;
    lv_obj_t * first = NULL;
    for(k = 0; k < lv_obj_get_child_count(items); k++) {
        lv_obj_t * c = lv_obj_get_child(items, k);
        if(c && lv_obj_check_type(c, &lv_button_class)) { first = c; break; }
    }
    if(first) {
        lv_obj_send_event(first, LV_EVENT_CLICKED, NULL);
        printf("[selftest] click item -> in_example=%d\n", (int)lv_learn_browser_in_example());
        if(!lv_learn_browser_in_example()) fail++;

        /* 点“源码”：能进阅读屏、能读回来、能关掉 */
        lv_learn_browser_show_source(lv_learn_chapters[tch].first);
        int src_ok = lv_learn_browser_in_source();
        const char * st = lv_learn_src_text(lv_learn_chapters[tch].first);
        printf("[selftest] source -> open=%d len=%d\n", src_ok, (int)(st ? strlen(st) : 0));
        if(!src_ok || !st || strlen(st) < 20) fail++;
        lv_learn_browser_close_source();
        if(lv_learn_browser_in_source()) fail++;

        lv_learn_browser_back();
        printf("[selftest] click back -> active==menu? %d\n", (int)(lv_screen_active() == lv_learn_browser_menu()));
        if(lv_screen_active() != lv_learn_browser_menu()) fail++;
    }

    printf("[selftest] %s\n", fail ? "FAILED" : "done");
    return fail ? 1 : 0;
}

/* ---------------------------------------------------------------- */
/* 主循环                                                            */
/* ---------------------------------------------------------------- */
static void run_loop(void)
{
    for(;;) {
        uint32_t d = lv_timer_handler();
        if(d > 10) d = 10;
        lv_delay_ms(d ? d : 1);
    }
}

static void run_demo(const char * name)
{
    init_display(800, 480, "LVGL 9.5 demo");
#if LV_USE_DEMO_WIDGETS
    if(!strcmp(name, "widgets"))   { lv_demo_widgets(); run_loop(); }
#endif
#if LV_USE_DEMO_MUSIC
    if(!strcmp(name, "music"))     { lv_demo_music(); run_loop(); }
#endif
#if LV_USE_DEMO_BENCHMARK
    if(!strcmp(name, "benchmark")) { lv_demo_benchmark(); run_loop(); }
#endif
#if LV_USE_DEMO_STRESS
    if(!strcmp(name, "stress"))    { lv_demo_stress(); run_loop(); }
#endif
    printf("[demo] 不认识的 demo: %s\n", name);
}

int main(int argc, char ** argv)
{
    const char * mode = (argc > 1) ? argv[1] : "";

    /* 黑匣子先装上：之后任何未处理异常都会留下 crash_*.txt */
    SetUnhandledExceptionFilter(crash_filter);

    if(!strcmp(mode, "crashtest")) {          /* 验证黑匣子用：故意空指针 */
        printf("[crashtest] 故意制造空指针访问...\n");
        fflush(stdout);
        volatile int * p = NULL;
        *p = 1;
        return 0;
    }

    lv_init();
    init_fonts();

    /* demo 自己管窗口 */
    if(!strcmp(mode, "widgets") || !strcmp(mode, "music") ||
       !strcmp(mode, "benchmark") || !strcmp(mode, "stress")) {
        run_demo(mode);
        return 0;
    }

    init_display(800, 480, "LVGL 9.5 官方示例");

    lv_theme_t * th = lv_theme_default_init(g_disp, lv_palette_main(LV_PALETTE_BLUE),
                                            lv_palette_main(LV_PALETTE_RED), true,
                                            g_cjk ? g_font_item : &lv_font_montserrat_16);
    lv_display_set_theme(g_disp, th);

    if(!strcmp(mode, "selftest")) {
        int r = selftest();
        return r;
    }
    if(!strcmp(mode, "shot")) {
        const char * out = (argc > 2) ? argv[2] : "learn/doc/learn_shot.bmp";
        const char * ex  = (argc > 3) ? argv[3] : NULL;
        return shot(out, ex);
    }
    if(mode[0] && mode[0] == 'l') {           /* lv_example_xxx 直接跑 */
        int idx = lv_learn_find(mode);
        if(idx < 0) { printf("[main] 找不到示例: %s\n", mode); return 2; }
        lv_learn_browser_start();
        lv_learn_browser_run(idx);
        run_loop();
        return 0;
    }

    lv_learn_browser_start();
    run_loop();
    return 0;
}
