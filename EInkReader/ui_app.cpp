#include "ui_app.h"
#include "hal_button.h"
#include "hal_display.h"
#include "hal_storage.h"
#include "core_txt.h"
#include "core_font.h"
#include "core_wifi.h"
#include <epdiy.h>
#include <SD_MMC.h>
#include "core_bookmark.h"

#include "hal_power.h"

static constexpr unsigned long IDLE_SLEEP_MS = 5UL * 60UL * 1000UL; // 5 分钟无操作休眠
static unsigned long s_last_active_ms = 0;

static bool          s_bm_dirty    = false;
static unsigned long s_bm_dirty_ms = 0;
static constexpr unsigned long BM_SAVE_DELAY_MS = 2000UL; // 停顿 2 秒写卡
enum UiPage {
  PAGE_HOME = 0,
  PAGE_SHELF,
  PAGE_READING,
  PAGE_WIFI,
  PAGE_FILES
};

enum HomeItem {
  HOME_SHELF = 0,
  HOME_WIFI,
  HOME_FILES,
  HOME_CLEAR,
  HOME_COUNT  // 自动等于 4，写循环和取模不用硬编码数字
};

struct HomeCard {
  const char* title;
  const char* subtitle;
};

static const HomeCard HOME_CARDS[HOME_COUNT] = {
  {"我的书架", "打开 /books 中的电子书"},
  {"Wi-Fi 传书", "开启热点上传 .txt / .bin"},
  {"文件管理", "查看 /books 与 /fonts 内容"},
  {"全屏刷新", "清除屏幕残影"}
};

static constexpr int SCREEN_W  = 1072;
static constexpr int CARD_X    = 60;
static constexpr int CARD_W    = SCREEN_W - CARD_X * 2; // 952
static constexpr int CARD_Y0   = 170;
static constexpr int CARD_H    = 140;
static constexpr int CARD_STEP = 180;

static UiPage s_page = PAGE_HOME;
static int    s_home_idx = 0; 

#define MAX_BOOKS 32
#define SHELF_PAGE_SIZE 8  // 书架一屏最多画 8 本

static constexpr int BOOK_NAME_LEN   = 64;   
static constexpr int SHELF_Y0        = 155;
static constexpr int SHELF_ITEM_H    = 116;  
static constexpr int SHELF_STEP      = 140;

static char s_books[MAX_BOOKS][BOOK_NAME_LEN];
static int  s_book_count = 0;
static int  s_shelf_idx  = 0;
static int  s_fast_count = 0;
static char s_current_book[BOOK_NAME_LEN] = "";

#define MAX_FILES 32
#define FILES_PAGE_SIZE 8

static StorageEntry s_files[MAX_FILES];
static int  s_file_count     = 0;
static int  s_file_dir       = 0;      // 0 = "/books", 1 = "/fonts"
static int  s_file_idx       = 0;      // 0 固定为"[切换目录]"，1..s_file_count 是文件
static bool s_file_menu_open = false;  // 操作菜单弹窗开关
static int  s_file_menu_idx  = 0;      // 0=打开/切字体, 1=删除, 2=取消
static char s_file_msg[64]   = "";     // 底栏状态提示

static void draw_thick_rect(int x, int y, int w, int h, 
    int thickness, uint8_t color, uint8_t* fb){
        epd_fill_rect({x,y,w,thickness},color,fb);
        epd_fill_rect({x,y+h-thickness,w,thickness},color,fb);
        epd_fill_rect({x,y,thickness,h},color,fb);
        epd_fill_rect({x+w-thickness,y,thickness,h},color,fb);
}

static const char* current_file_dir(){
    return (s_file_dir == 0) ? "/books" : "/fonts";
}

static void reload_files_dir(){
    s_file_count = hal_storage_list_dir(current_file_dir(), s_files, MAX_FILES);
    if (s_file_count < 0) s_file_count = 0;
    if (s_file_idx > s_file_count) s_file_idx = s_file_count;
}

static void format_file_size(uint32_t bytes, char* buf, size_t sz){
    if (!buf || sz == 0) return;

    if (bytes < 1024U) {
        snprintf(buf, sz, "%u B", static_cast<unsigned>(bytes));
    } else if (bytes < 1024U * 1024U) {
        snprintf(buf, sz, "%u KB", static_cast<unsigned>(bytes / 1024U));
    } else {
        snprintf(buf, sz, "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    }
}
static const char* LAST_BOOK_PATH = "/bookmarks/last_book.txt";

static bool save_last_book(const char* name){
    if (name && name[0] != '\0') {
        fs::File f = hal_storage_open_write(LAST_BOOK_PATH);
        if (!f) {
            return false;
        }
        size_t len = strlen(name);
        size_t written = f.write(reinterpret_cast<const uint8_t*>(name), len);
        f.close();
        return (written == len);
    }

    if (hal_storage_file_exists(LAST_BOOK_PATH)) {
        return hal_storage_remove(LAST_BOOK_PATH);
    }
    return true;
}

static bool load_last_book(char* out, size_t sz) {
    if (!out || sz == 0) {
        return false;
    }
    out[0] = '\0';

    if (!hal_storage_file_exists(LAST_BOOK_PATH)) {
        return false;
    }

    fs::File f = hal_storage_open_read(LAST_BOOK_PATH);
    if (!f) {
        return false;
    }

    size_t n = f.read(reinterpret_cast<uint8_t*>(out), sz - 1);
    f.close();
    out[n] = '\0';

    while (n > 0 && (out[n - 1] == '\r' || out[n - 1] == '\n')) {
        out[--n] = '\0';
    }

    return (out[0] != '\0');
}

static void draw_home(bool full_refresh = false, const char* custom_footer = nullptr){
    uint8_t* fb = hal_display_get_fb();
    if(!fb) return;
    hal_display_fill_white();

    int font_h = core_font_get_size();
    int line_box_h = font_h +16;

    core_font_draw_text(40,  35, 460, line_box_h, "E-Ink Reader", fb);
    core_font_draw_text(560, 35, 220, line_box_h, SD_MMC.cardType() ? "SD 正常" : "SD 异常", fb);

    int pct = hal_power_get_battery_pct();
    char bat_buf[24];
    if (pct < 0) {
        snprintf(bat_buf, sizeof(bat_buf), "USB 供电");
    } else {
        snprintf(bat_buf, sizeof(bat_buf), "电量 %d%%", pct);
    }
    core_font_draw_text(800, 35, 240, line_box_h, bat_buf, fb);
    epd_fill_rect({30,105,SCREEN_W-60,4},0x00,fb);

    for(int i = 0;i<HOME_COUNT;i++){
        int cy = CARD_Y0 + i*CARD_STEP;
        bool selected = (i== s_home_idx);

        if (selected){
            draw_thick_rect(CARD_X,cy,CARD_W,CARD_H,4,0x00,fb);
            epd_fill_rect({CARD_X,cy,18,CARD_H},0x00,fb);
        }else{
            draw_thick_rect(CARD_X,cy,CARD_W,CARD_H,2,0x80,fb);
        }

        int text_x = CARD_X + 48;
        int text_w = CARD_W - 72;
        int title_y = cy + 24;
        int sub_y = cy + 24 + font_h + 16;

        core_font_draw_text(text_x, title_y, text_w, line_box_h, HOME_CARDS[i].title, fb);
        core_font_draw_text(text_x, sub_y,   text_w, line_box_h, HOME_CARDS[i].subtitle, fb);
    }

    epd_fill_rect({30,1350,SCREEN_W-60,2},0x80,fb);
    if (custom_footer != nullptr) {
    core_font_draw_text(40, 1380, SCREEN_W - 80, line_box_h, custom_footer, fb);
    } else {
        core_font_draw_text(40, 1380, SCREEN_W - 80, line_box_h, "01下  02上  03进入  长按03休眠", fb);
    }
    if(full_refresh){
        hal_display_update_full();
    }else{
        hal_display_update_fast();
    }
}


static void draw_wifi_page(){
    uint8_t* fb = hal_display_get_fb();
    if(!fb) return;
    hal_display_fill_white();

    int font_h = core_font_get_size();
    int line_box_h = font_h + 16;

    core_font_draw_text(40, 35, 500, line_box_h, "E-Ink Reader", fb);
    core_font_draw_text(820, 35, 220, line_box_h, SD_MMC.cardType() ? "SD 已挂载" : "SD 未挂载", fb);
    epd_fill_rect({30, 105, SCREEN_W - 60, 4}, 0x00, fb);

    int cy = 240;
    int ch = 480;
    draw_thick_rect(CARD_X, cy, CARD_W, ch, 3, 0x00, fb);
    epd_fill_rect({CARD_X, cy, 18, ch}, 0x00, fb);

    int text_x = CARD_X + 48;
    int text_w = CARD_W - 72;

    core_font_draw_text(text_x, cy + 40,  text_w, line_box_h, "Wi-Fi 传书模式", fb);
    epd_fill_rect({text_x, cy + 100, text_w - 20, 2}, 0x80, fb);

    core_font_draw_text(text_x, cy + 135, text_w, line_box_h, "热点名: EInkReader_AP", fb);
    core_font_draw_text(text_x, cy + 215, text_w, line_box_h, "密码: 12345678", fb);
    core_font_draw_text(text_x, cy + 295, text_w, line_box_h, "网址: http://192.168.4.1", fb);
    core_font_draw_text(text_x, cy + 385, text_w, line_box_h, "连接热点后，在浏览器打开网址上传", fb);

    epd_fill_rect({30, 1350, SCREEN_W - 60, 2}, 0x80, fb);
    core_font_draw_text(420, 1380, 320, line_box_h, "短按 03 退出", fb);

    hal_display_update_full();
}


static void draw_shelf_page(bool full_refresh = false){
    uint8_t* fb = hal_display_get_fb();
    if (!fb) return;
    hal_display_fill_white();

    
    int font_h = core_font_get_size();
    int line_box_h = font_h + 16;
    
    char count_buf[32];
    snprintf(count_buf, sizeof(count_buf), "共 %d 本", s_book_count);
    core_font_draw_text(40,  35, 500, line_box_h, "我的书架", fb);
    core_font_draw_text(820, 35, 220, line_box_h, count_buf, fb);
    epd_fill_rect({30, 105, SCREEN_W - 60, 4}, 0x00, fb);

    epd_fill_rect({30, 1350, SCREEN_W - 60, 2}, 0x80, fb);
    core_font_draw_text(70,  1380, 160, line_box_h, "01下", fb);
    core_font_draw_text(260, 1380, 160, line_box_h, "02上", fb);
    core_font_draw_text(460, 1380, 220, line_box_h, "03打开", fb);
    core_font_draw_text(720, 1380, 300, line_box_h, "长按03返回", fb);

    if(s_book_count == 0){
        core_font_draw_text(180,620,720,line_box_h,"暂无书籍，请传书",fb);
    }else{
        int start = (s_shelf_idx / SHELF_PAGE_SIZE) * SHELF_PAGE_SIZE;
        for (int i = 0; i < SHELF_PAGE_SIZE&&(start+i)<s_book_count; i++){
            int book_idx = start + i;
            int cy = SHELF_Y0 + i * SHELF_STEP;
            bool selected = (book_idx == s_shelf_idx);

            if (selected){
                draw_thick_rect(CARD_X, cy, CARD_W, SHELF_ITEM_H, 4, 0x00, fb);
                epd_fill_rect({CARD_X, cy, 18, SHELF_ITEM_H}, 0x00, fb);
            }else{
                draw_thick_rect(CARD_X, cy, CARD_W, SHELF_ITEM_H, 2, 0x80, fb);
            }
            int text_y = cy + (SHELF_ITEM_H - font_h) / 2;
            core_font_draw_text(CARD_X + 48, text_y, CARD_W - 72, line_box_h, s_books[book_idx], fb);
        }
    }

    if(full_refresh) {
        hal_display_update_full();
    }else{
        hal_display_update_fast();
    }
}


static void draw_read_page(){
    uint8_t* fb = hal_display_get_fb();
    if (!fb) return;

    int font_h = core_font_get_size();
    int line_box_h = font_h + 16;

    epd_fill_rect({30, 1380, SCREEN_W - 60, 2}, 0x80, fb);

    uint32_t total = core_txt_get_file_size();
    float pct = (total > 0) 
    ? static_cast<float>(static_cast<double>(core_txt_get_offset()) * 100.0 / total): 0.0f;

    char footer[64];
    snprintf(footer, sizeof(footer), "第 %d / %d 页   %.1f%%", core_txt_get_page_index() + 1, core_txt_get_total_pages(),pct);
    core_font_draw_text(40, 1394, SCREEN_W - 80, line_box_h, footer, fb);
}


static void draw_files_page(bool full_refresh = false) {
    uint8_t* fb = hal_display_get_fb();
    if (!fb) return;
    hal_display_fill_white();

    int font_h = core_font_get_size();
    int line_box_h = font_h + 16;

    // 1. 顶部栏
    char title_buf[48];
    char count_buf[32];
    snprintf(title_buf, sizeof(title_buf), "文件: %s", current_file_dir());
    snprintf(count_buf, sizeof(count_buf), "共 %d 个", s_file_count);
    core_font_draw_text(40,  35, 620, line_box_h, title_buf, fb);
    core_font_draw_text(820, 35, 220, line_box_h, count_buf, fb);
    epd_fill_rect({30, 105, SCREEN_W - 60, 4}, 0x00, fb);

    // 2. 列表（0 = 切换目录，1..s_file_count = 文件）
    int total = s_file_count + 1;
    int start = (s_file_idx / SHELF_PAGE_SIZE) * SHELF_PAGE_SIZE;

    for (int i = 0; i < SHELF_PAGE_SIZE && (start + i) < total; ++i) {
        int item_idx = start + i;
        int cy = SHELF_Y0 + i * SHELF_STEP;
        bool selected = (item_idx == s_file_idx);

        if (selected) {
            draw_thick_rect(CARD_X, cy, CARD_W, SHELF_ITEM_H, 4, 0x00, fb);
            epd_fill_rect({CARD_X, cy, 18, SHELF_ITEM_H}, 0x00, fb);
        } else {
            draw_thick_rect(CARD_X, cy, CARD_W, SHELF_ITEM_H, 2, 0x80, fb);
        }

        int text_y = cy + (SHELF_ITEM_H - font_h) / 2;

        if (item_idx == 0) {
            const char* switch_label = (s_file_dir == 0) ? "[切换到 /fonts]" : "[切换到 /books]";
            core_font_draw_text(CARD_X + 48, text_y, CARD_W - 72, line_box_h, switch_label, fb);
        } else {
            const StorageEntry& entry = s_files[item_idx - 1];
            char size_buf[24];
            format_file_size(entry.size, size_buf, sizeof(size_buf));

            core_font_draw_text(CARD_X + 48, text_y, CARD_W - 260, line_box_h, entry.name, fb);
            core_font_draw_text(CARD_X + CARD_W - 200, text_y, 180, line_box_h, size_buf, fb);
        }
    }
// 3. 操作弹窗
    if (s_file_menu_open) {
        constexpr int MENU_W   = 540;
        constexpr int MENU_H   = 360;
        constexpr int MENU_X   = (SCREEN_W - MENU_W) / 2; // 266
        constexpr int MENU_Y   = 480;
        constexpr int ROW_H    = 90;
        constexpr int ROW_GAP  = 15;
        constexpr int PAD_X    = 36;
        constexpr int PAD_Y    = 30;

        epd_fill_rect({MENU_X, MENU_Y, MENU_W, MENU_H}, 0xFF, fb);
        draw_thick_rect(MENU_X, MENU_Y, MENU_W, MENU_H, 4, 0x00, fb);

        const char* menu_labels[3] = {
            (s_file_dir == 0) ? "打开阅读" : "设为当前字体",
            "删除此文件",
            "取消"
        };

        for (int i = 0; i < 3; ++i) {
            int ry = MENU_Y + PAD_Y + i * (ROW_H + ROW_GAP);
            int rx = MENU_X + PAD_X;
            int rw = MENU_W - PAD_X * 2;
            bool m_sel = (i == s_file_menu_idx);

            if (m_sel) {
                draw_thick_rect(rx, ry, rw, ROW_H, 3, 0x00, fb);
                epd_fill_rect({rx, ry, 14, ROW_H}, 0x00, fb);
            } else {
                draw_thick_rect(rx, ry, rw, ROW_H, 2, 0x80, fb);
            }

            int ty = ry + (ROW_H - font_h) / 2;
            core_font_draw_text(rx + 36, ty, rw - 52, line_box_h, menu_labels[i], fb);
        }
    }

    // 4. 底部栏
    epd_fill_rect({30, 1350, SCREEN_W - 60, 2}, 0x80, fb);
    const char* footer = (s_file_msg[0] != '\0') ? s_file_msg : "01下  02上  03选择  长按03返回";
    core_font_draw_text(40, 1380, SCREEN_W - 80, line_box_h, footer, fb);

    if (full_refresh) {
        hal_display_update_full();
    } else {
        hal_display_update_fast();
    }
}

static void flush_reading(bool force_full) {
    if (force_full) {
        s_fast_count = 0;
        hal_display_update_full();
        return;
    }

    s_fast_count++;
    if (s_fast_count >= 15) {
        s_fast_count = 0;
        hal_display_update_full();
    } else {
        hal_display_update_fast();
    }
}


static void render_current_page() {
    switch (s_page) {
        case PAGE_HOME:
            draw_home(false);
            break;
        case PAGE_SHELF:
            draw_shelf_page(false);
            break;
        case PAGE_FILES:
            draw_files_page(false);
            break;
        case PAGE_WIFI:
            draw_wifi_page();
            break;
        case PAGE_READING:
            if(core_txt_render_page()){
                draw_read_page();
                flush_reading(true);
            }
            break;
    }
}


void ui_app_init(){
    s_last_active_ms = millis();
    char last_book[BOOK_NAME_LEN] = "";
    if (hal_power_is_wakeup_from_sleep() && load_last_book(last_book, sizeof(last_book))) {
        char path[BOOK_NAME_LEN + 16];
        snprintf(path, sizeof(path), "/books/%s", last_book);
        if (core_txt_open(path)) {
            strncpy(s_current_book, last_book, BOOK_NAME_LEN - 1);
            s_current_book[BOOK_NAME_LEN - 1] = '\0';
            uint32_t saved_offset = 0;
            if (core_bookmark_load(s_current_book, &saved_offset) && saved_offset > 0) {
                core_txt_seek_offset(saved_offset);
            }
            if (core_txt_render_page()) {
                s_page = PAGE_READING;
                s_fast_count = 0;
                draw_read_page();
                flush_reading(true);
                s_last_active_ms = millis();  
                return;
            }
            core_txt_close();
            s_current_book[0] = '\0';
        }
        
        save_last_book("");
    }

    s_page = PAGE_HOME;
    s_home_idx = 0;
    s_last_active_ms = millis();
    draw_home(true);
}


void ui_app_update(){
    if(s_page == PAGE_WIFI){
        s_last_active_ms = millis();
        static bool last_sample = false;
        static bool pressed_once = false;
        static unsigned long changed_at_ms = 0;
    
        const bool pressed = hal_button_is_ok_pressed_digital();
        const unsigned long now_ms = millis();
        
        core_wifi_update();
        if (pressed != last_sample) {
        last_sample = pressed;
        changed_at_ms = now_ms;
        } else if (now_ms - changed_at_ms >= 30) {
        if (pressed) {
        pressed_once = true;  // 03 已稳定按下
        } else if (pressed_once) {
        pressed_once = false;  // 03 已稳定松开
        if (core_wifi_stop()) {
            s_page = PAGE_HOME;
            draw_home(false);
        }
    }
    }
        
        delay(1);
        return; 
    }
    ButtonEvent ev = hal_button_get_event();
    if (ev == BTN_NONE) {
        if (s_bm_dirty && s_page == PAGE_READING && s_current_book[0] != '\0'
            && (millis() - s_bm_dirty_ms >= BM_SAVE_DELAY_MS)) {
            core_bookmark_save(s_current_book, core_txt_get_offset());
            s_bm_dirty = false;
        }
        if (millis() - s_last_active_ms >= IDLE_SLEEP_MS) {
            if (s_page == PAGE_READING && s_current_book[0] != '\0') {
                core_bookmark_save(s_current_book, core_txt_get_offset());
                s_bm_dirty = false;
                save_last_book(s_current_book);
                core_txt_close();
            } else {
                save_last_book("");
            }
            hal_power_deep_sleep();
        }
        delay(10);
        return;
}
s_last_active_ms = millis();

    switch (s_page) {
        case PAGE_HOME:
            if(ev == BTN_NEXT_SHORT){
                s_home_idx = (s_home_idx + 1) % HOME_COUNT;
                draw_home(false);
            }else if(ev == BTN_OK_LONG){
                draw_home(true,"已休眠，按03唤醒");
                save_last_book("");
                hal_power_deep_sleep();

            }
            else if(ev == BTN_PREV_SHORT){
                s_home_idx = (s_home_idx + HOME_COUNT - 1) % HOME_COUNT;
                draw_home(false);
            }else if(ev == BTN_OK_SHORT){
                switch (s_home_idx)
                {
                case HOME_SHELF:
                    s_book_count = hal_storage_list_books(s_books, MAX_BOOKS);
                    if (s_book_count < 0) s_book_count = 0;
                    if (s_shelf_idx >= s_book_count) s_shelf_idx = 0;    
                    s_page = PAGE_SHELF;
                    draw_shelf_page(false);
                    break;
                
                case HOME_WIFI:
                    if(core_wifi_start()){
                        s_page = PAGE_WIFI;
                        draw_wifi_page();
                    }
                    break;

                case HOME_FILES:
                    s_file_dir = 0;
                    s_file_idx = 0;
                    s_file_menu_open = false;
                    s_file_msg[0] = '\0';
                    reload_files_dir();
                    s_page = PAGE_FILES;
                    draw_files_page(false);
                    break;
                case HOME_CLEAR:
                hal_display_clear();
                    draw_home(true); 
                    break;
                }
            }
            break;
        
        
        case PAGE_SHELF:
            if(ev == BTN_OK_LONG){
                s_page = PAGE_HOME;
                draw_home(false);
                break;
            }
            if(s_book_count <= 0) break;
            if(ev == BTN_NEXT_SHORT){
                s_shelf_idx = (s_shelf_idx+1)%s_book_count;
                draw_shelf_page(false);
            }else if (ev == BTN_PREV_SHORT) {
                    s_shelf_idx = (s_shelf_idx + s_book_count - 1) % s_book_count;
                    draw_shelf_page(false);
                } else if (ev == BTN_OK_SHORT) {
                    char path[BOOK_NAME_LEN + 16];
                    snprintf(path, sizeof(path), "/books/%s", s_books[s_shelf_idx]);
                    if (core_txt_open(path)) {
                        strncpy(s_current_book, s_books[s_shelf_idx], BOOK_NAME_LEN - 1);
                        s_current_book[BOOK_NAME_LEN - 1] = '\0';
                        
                        uint32_t saved_offset = 0;
                        if (core_bookmark_load(s_books[s_shelf_idx], &saved_offset) && saved_offset > 0) {
                        core_txt_seek_offset(saved_offset);
                        }
                        if (core_txt_render_page()) {
                            s_page = PAGE_READING;
                            s_fast_count = 0;
                            draw_read_page();
                            flush_reading(true);
                        } else {
                            core_txt_close();
                            s_current_book[0] = '\0';
                            draw_shelf_page(false);
                        }
                    }
                }
                break;

        case PAGE_READING:
                if (ev == BTN_NEXT_SHORT) {
                    if (core_txt_next_page()) {
                        s_bm_dirty = true;
                        s_bm_dirty_ms = millis();
                        draw_read_page();
                        flush_reading(false);
                    }
                } else if (ev == BTN_PREV_SHORT) {
                    if (core_txt_prev_page()) {
                        s_bm_dirty = true;
                        s_bm_dirty_ms = millis();
                        draw_read_page();
                        flush_reading(false);
                    }
                } else if (ev == BTN_OK_SHORT) {
                    hal_display_clear();
                    if (core_txt_render_page()) {
                        draw_read_page();
                        flush_reading(true);
                    }
                    
                    
                } else if (ev == BTN_OK_LONG) {
                    s_book_count = hal_storage_list_books(s_books, MAX_BOOKS);
                    if (s_book_count < 0) s_book_count = 0;
                    if (s_shelf_idx >= s_book_count) s_shelf_idx = 0;
                    core_bookmark_save(s_current_book, core_txt_get_offset());
                    s_bm_dirty = false;
                    core_txt_close();
                    s_current_book[0] = '\0';
                    s_page = PAGE_SHELF;
                    draw_shelf_page(false);
                }
                break;
        case PAGE_FILES:
            s_file_msg[0] = '\0';

                if (!s_file_menu_open) {
                    int total = s_file_count + 1;
                    if (ev == BTN_OK_LONG) {
                        s_page = PAGE_HOME;
                        draw_home(false);
                    } else if (ev == BTN_NEXT_SHORT) {
                        s_file_idx = (s_file_idx + 1) % total;
                        draw_files_page(false);
                    } else if (ev == BTN_PREV_SHORT) {
                        s_file_idx = (s_file_idx + total - 1) % total;
                        draw_files_page(false);
                    } else if (ev == BTN_OK_SHORT) {
                        if (s_file_idx == 0) {
                            s_file_dir = 1 - s_file_dir;
                            s_file_idx = 0;
                            reload_files_dir();
                            draw_files_page(false);
                        } else {
                            s_file_menu_open = true;
                            s_file_menu_idx = 0;
                            draw_files_page(false);
                        }
                    }
                } else {
                    if (ev == BTN_OK_LONG) {
                        s_file_menu_open = false;
                        draw_files_page(false);
                    } else if (ev == BTN_NEXT_SHORT) {
                        s_file_menu_idx = (s_file_menu_idx + 1) % 3;
                        draw_files_page(false);
                    } else if (ev == BTN_PREV_SHORT) {
                        s_file_menu_idx = (s_file_menu_idx + 2) % 3;
                        draw_files_page(false);
                    } else if (ev == BTN_OK_SHORT) {
                        if (s_file_idx <= 0 || s_file_idx > s_file_count) {
                            s_file_menu_open = false;
                            draw_files_page(false);
                            break;
                        }

                        const char* file_name = s_files[s_file_idx - 1].name;
                        char full_path[128];
                        snprintf(full_path, sizeof(full_path), "%s/%s", current_file_dir(), file_name);

                        switch (s_file_menu_idx) {
                            case 0: // 打开阅读 / 设为当前字体
                                if (s_file_dir == 0) {
                                    if (core_txt_open(full_path)) {
                                        strncpy(s_current_book, file_name, BOOK_NAME_LEN - 1);
                                        s_current_book[BOOK_NAME_LEN - 1] = '\0';

                                        uint32_t saved_offset = 0;
                                        if (core_bookmark_load(s_current_book, &saved_offset) && saved_offset > 0) {
                                            core_txt_seek_offset(saved_offset);
                                        }

                                        if (core_txt_render_page()) {
                                            s_file_menu_open = false;
                                            s_page = PAGE_READING;
                                            s_fast_count = 0;
                                            draw_read_page();
                                            flush_reading(true);
                                        } else {
                                            core_txt_close();
                                            s_current_book[0] = '\0';
                                            s_file_menu_open = false;
                                            snprintf(s_file_msg, sizeof(s_file_msg), "文件无法渲染");
                                            draw_files_page(false);
                                        }
                                    } else {
                                        s_file_menu_open = false;
                                        snprintf(s_file_msg, sizeof(s_file_msg), "打开文件失败");
                                        draw_files_page(false);
                                    }
                                } else {
                                    // 必须先拷贝旧路径，core_font_init 内部会先 deinit 清空 s_font_path
                                    char old_font[96];
                                    strncpy(old_font, core_font_get_path(), sizeof(old_font) - 1);
                                    old_font[sizeof(old_font) - 1] = '\0';

                                    if (core_font_init(full_path)) {
                                        core_font_save_config(full_path);
                                        s_file_menu_open = false;
                                        snprintf(s_file_msg, sizeof(s_file_msg), "已切换字体");
                                        draw_files_page(true);
                                    } else {
                                        if (old_font[0] != '\0') {
                                            core_font_init(old_font);
                                        }
                                        s_file_menu_open = false;
                                        snprintf(s_file_msg, sizeof(s_file_msg), "字体加载失败");
                                        draw_files_page(false);
                                    }
                                }
                                break;

                            case 1: // 删除此文件
                                if (s_file_dir == 1 && strcmp(full_path, core_font_get_path()) == 0) {
                                    s_file_menu_open = false;
                                    snprintf(s_file_msg, sizeof(s_file_msg), "当前字体不可删");
                                    draw_files_page(false);
                                } else if (hal_storage_remove(full_path)) {
                                    if (s_file_dir == 0) {
                                        char bm_path[128];
                                        snprintf(bm_path, sizeof(bm_path), "/bookmarks/%s.bm", file_name);
                                        if (SD_MMC.exists(bm_path)) {
                                            hal_storage_remove(bm_path);
                                        }
                                        char idx_path[128];
                                        snprintf(idx_path,sizeof(idx_path),"/bookmarks/%s.idx",file_name);
                                        if(SD_MMC.exists(idx_path)){
                                            hal_storage_remove(idx_path);
                                        }
                                    }
                                    s_file_menu_open = false;
                                    reload_files_dir();
                                    snprintf(s_file_msg, sizeof(s_file_msg), "已删除");
                                    draw_files_page(false);
                                } else {
                                    s_file_menu_open = false;
                                    snprintf(s_file_msg, sizeof(s_file_msg), "删除失败");
                                    draw_files_page(false);
                                }
                                break;

                            case 2: // 取消
                                s_file_menu_open = false;
                                draw_files_page(false);
                                break;
                        }
                    }
                }
                break;
            
        
        default:
            break;
        }
    delay(10);
}