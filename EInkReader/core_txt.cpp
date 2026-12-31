#include "core_txt.h"
#include <string.h>
#include "hal_storage.h"
#include "hal_display.h"
#include "core_font.h"
#include <SD_MMC.h>

#define MAX_TXT_PAGES 32768
static char s_page_buf[4096];
static const char* FONT_CFG_PATH = "/bookmarks/font.cfg";

static uint32_t s_start_offset = 0;

static bool s_txt_open = false;
static int s_current_page;
static int s_know_pages;
static fs::File s_txt_file;  
static uint32_t s_txt_file_size;
static uint32_t* page_offsets = nullptr;
static uint32_t s_next_offset = 0;


static bool load_page_index(const char* idx_path, uint32_t font_hash);
static bool build_and_save_page_index(const char* idx_path, uint32_t font_hash);
struct PageIndexHeader {
  char     magic[4];    // "PIDX"
  uint32_t file_size;   // 文件总字节数
  uint16_t font_size;   // 当前字号 (36 / 44)
  uint16_t reserved;    // 0
  uint32_t font_hash;   // 字库路径哈希
  uint32_t page_count;  // 总页数
};

static uint32_t calc_str_hash(const char* s) {
  uint32_t h = 2166136261U;
  if(!s) return h;
  while (s && *s) {
    h ^= static_cast<uint8_t>(*s++);
    h *= 16777619U;
  }
  return h;
}

static bool build_idx_path(const char* book_path, char* out, size_t sz ){
    if(!book_path || !out ||sz == 0) return false;
    const char* slash = strrchr(book_path,'/');
    const char* name = slash ? (slash + 1) : book_path;
    if(name[0] == '\0') return false;

    int n = snprintf(out,sz,"/bookmarks/%s.idx",name);
    return (n>0 && static_cast<size_t>(n) < sz);
}

bool core_txt_open(const char* path){
    // 1. 参数检查：path 为空直接返回 false
    if(path == nullptr || path[0] == '\0') return false;
    if (page_offsets == nullptr) {
    page_offsets = static_cast<uint32_t*>(ps_malloc(MAX_TXT_PAGES * sizeof(uint32_t)));
    if (page_offsets == nullptr) return false;
}
  // 2. 如果之前开着别的书，先 core_txt_close()
    if (s_txt_open == true){
        core_txt_close();
    }
  
  // 3. 打开文件并读取总大小；打不开或大小为 0 就清理并返回 false
  s_txt_file = hal_storage_open_read(path);
  if(!s_txt_file ) return false;

  s_txt_file_size = s_txt_file.size();
  if(s_txt_file_size == 0){
    s_txt_file.close();
    return false;
  }

  // 4. 读前 3 字节看是不是 UTF-8 BOM (0xEF 0xBB 0xBF)，决定第 0 页起点是 3 还是 0
  uint8_t bom[3] = {0};
  size_t start_offset = 0;
  if(s_txt_file_size >= 3 && s_txt_file.read(bom, 3) == 3){
    if(bom[0] == 0xEF && bom[1] == 0xBB && bom[2] == 0xBF){
        start_offset = 3;
    }
  }

  if (start_offset >= s_txt_file_size){
    core_txt_close();
    return false;
  }
  s_txt_file.seek(start_offset);
  
  // 5. 初始化页码为 0、已知页数等状态，返回 true
  s_txt_open = true;
  s_current_page = 0;
  s_know_pages = 1;
  s_next_offset = 0;
  s_start_offset = start_offset;
  page_offsets[0] = start_offset;
  char idx_path[128];
    uint32_t font_hash = calc_str_hash(core_font_get_path());
    if (build_idx_path(path, idx_path, sizeof(idx_path))) {
        if (!load_page_index(idx_path, font_hash)) {
            build_and_save_page_index(idx_path, font_hash);
        }
    }
  return true;
}

void core_txt_close(){
    if (s_txt_file) s_txt_file.close();
    s_txt_open = false;
    s_current_page = 0;
    s_know_pages = 0;
    s_txt_file_size = 0;
    s_start_offset = 0;
    s_next_offset = 0;
}


bool core_txt_render_page(){
   
    if (!s_txt_open || s_current_page < 0 || 
        s_current_page >= s_know_pages || 
        s_current_page >= MAX_TXT_PAGES) return false;
    
    uint32_t offset = page_offsets[s_current_page];
    if(offset >= s_txt_file_size) return false;

    if (!s_txt_file.seek(offset)) return false;
    
    size_t n = s_txt_file.read((uint8_t*)s_page_buf,sizeof(s_page_buf) -1);
    if(n==0) return false;
    s_page_buf[n] = '\0';

    hal_display_fill_white();
    size_t consumed = core_font_draw_text(40, 60,
        SCREEN_WIDTH - 80, SCREEN_HEIGHT - 160,
        s_page_buf,
        hal_display_get_fb());

    s_next_offset = offset + consumed;
    return consumed > 0;
}


bool core_txt_next_page(){
    if (!s_txt_open) return false;

    if (s_current_page + 1 < s_know_pages){
        s_current_page++;
        return core_txt_render_page();
    }

    if(s_next_offset <= page_offsets[s_current_page] || 
        s_next_offset >= s_txt_file_size ||
         s_know_pages >= MAX_TXT_PAGES){
        return false;
    }

    page_offsets[s_know_pages] = s_next_offset;
    s_know_pages++;
    s_current_page++;

    if (!core_txt_render_page()){
        s_current_page--;
        s_know_pages--;
        return false;
    }
    return true;

}

bool core_txt_prev_page(){
    if(!s_txt_open) return false;

    if (s_current_page > 0) {
        s_current_page--;
        return core_txt_render_page();
    }

    // 2. 已经在第 0 页：如果已经到书头，不能再往前
    uint32_t cur_off = page_offsets[0];
    if (cur_off <= s_start_offset) {
        return false;
    }

    // 3. 估算回退步长（优先用当前页字节数，兜底 1024）
    uint32_t step = (s_next_offset > cur_off) ? (s_next_offset - cur_off) : 1024;
    uint32_t target = (cur_off > s_start_offset + step) ? (cur_off - step) : s_start_offset;

    // 4. 若不在书头，跳过可能切碎的 UTF-8 续字节（10xxxxxx）
    if (target > s_start_offset) {
        uint8_t probe[4] = {0};
        if (s_txt_file.seek(target)) {
            size_t got = s_txt_file.read(probe, sizeof(probe));
            size_t skip = 0;
            while (skip < got && (probe[skip] & 0xC0) == 0x80) {
                skip++;
            }
            target += skip;
        }
        if (target >= cur_off) {
            target = s_start_offset;
        }
    }

    page_offsets[0] = target;
    s_current_page = 0;
    s_know_pages = 1;
    s_next_offset = 0;
    return core_txt_render_page();
}


uint32_t core_txt_get_offset(){
    if(!s_txt_open || s_current_page >= s_know_pages) return 0;
    return page_offsets[s_current_page];
}    


uint32_t core_txt_get_file_size(){
    return s_txt_file_size;
}   


int core_txt_get_page_index(){
    return s_current_page;
}


bool core_txt_seek_offset(uint32_t offset) {
    if (!s_txt_open || s_know_pages <= 0 || offset >= s_txt_file_size) {
        return false;
    }

    int target = 0;
    for (int i = 0; i < s_know_pages; ++i) {
        if (page_offsets[i] <= offset) {
            target = i;
        } else {
            break;
        }
    }

    s_current_page = target;
    s_next_offset = (target + 1 < s_know_pages) ? page_offsets[target + 1] : s_txt_file_size;
    return true;
}

int core_txt_get_total_pages() {
    return s_txt_open ? s_know_pages : 0;
}

static bool load_page_index(const char* idx_path, uint32_t font_hash) {
    if (!idx_path || idx_path[0] == '\0') return false;

    fs::File f = SD_MMC.open(idx_path, FILE_READ);
    if (!f) return false;

    PageIndexHeader hdr;
    if (f.read(reinterpret_cast<uint8_t*>(&hdr), sizeof(hdr)) != sizeof(hdr)) {
        f.close();
        return false;
    }

    uint16_t cur_font_size = static_cast<uint16_t>(core_font_get_size());
    bool valid = (memcmp(hdr.magic, "PID2", 4) == 0)
              && hdr.file_size == s_txt_file_size
              && hdr.font_size == cur_font_size
              && hdr.font_hash == font_hash
              && hdr.page_count > 0
              && hdr.page_count <= MAX_TXT_PAGES;
    if (!valid) {
        f.close();
        return false;
    }

    size_t array_bytes = static_cast<size_t>(hdr.page_count) * sizeof(uint32_t);
    size_t read_bytes  = f.read(reinterpret_cast<uint8_t*>(page_offsets), array_bytes);
    f.close();
    if (read_bytes != array_bytes) {
        return false;
    }

    s_know_pages = static_cast<int>(hdr.page_count);
    return true;
}

static bool build_and_save_page_index(const char* idx_path, uint32_t font_hash) {
    unsigned long t0 = millis();
    uint32_t off = s_start_offset;
    int count = 0;

    while (off < s_txt_file_size && count < MAX_TXT_PAGES) {
        page_offsets[count++] = off;

        if (!s_txt_file.seek(off)) {
            break;
        }
        size_t n = s_txt_file.read(reinterpret_cast<uint8_t*>(s_page_buf),
                                   sizeof(s_page_buf) - 1);
        if (n == 0) {
            break;
        }
        s_page_buf[n] = '\0';

        size_t consumed = core_font_draw_text(
            40, 60, SCREEN_WIDTH - 80, SCREEN_HEIGHT - 160, s_page_buf, nullptr
        );
        if (consumed == 0) {
            break;
        }
        off += consumed;
    }

    s_know_pages = count;

    if (count > 0 && idx_path && idx_path[0] != '\0') {
        if (!SD_MMC.exists("/bookmarks")) {
            SD_MMC.mkdir("/bookmarks");
        }
        fs::File f = hal_storage_open_write(idx_path);
        if (f) {
            PageIndexHeader hdr = {};
            memcpy(hdr.magic, "PID2", 4);
            hdr.file_size  = s_txt_file_size;
            hdr.font_size  = static_cast<uint16_t>(core_font_get_size());
            hdr.font_hash  = font_hash;
            hdr.page_count = static_cast<uint32_t>(count);

            f.write(reinterpret_cast<const uint8_t*>(&hdr), sizeof(hdr));
            f.write(reinterpret_cast<const uint8_t*>(page_offsets),
                    static_cast<size_t>(count) * sizeof(uint32_t));
            f.close();
        }
    }

    printf("[TXT] built idx: %d pages in %lu ms\n", count, millis() - t0);
    return (count > 0);
}


bool core_font_save_config(const char* path){
    if(!path || path[0] == '\0') return false;
    
    fs::File f = hal_storage_open_write(FONT_CFG_PATH);
    if(!f){
        return false;
    }

    size_t len = strlen(path);
    size_t written = f.write(reinterpret_cast<const uint8_t*>(path), len);
    f.close();
    return (written == len);
}

bool core_font_load_config(char* out_path, size_t sz) {
    if (!out_path || sz == 0) {
        return false;
    }
    out_path[0] = '\0';

    if (!hal_storage_file_exists(FONT_CFG_PATH)) {
        return false;
    }

    fs::File f = hal_storage_open_read(FONT_CFG_PATH);
    if (!f) {
        return false;
    }

    size_t n = f.read(reinterpret_cast<uint8_t*>(out_path), sz - 1);
    f.close();
    out_path[n] = '\0';

    while (n > 0 && (out_path[n - 1] == '\r' || out_path[n - 1] == '\n')) {
        out_path[--n] = '\0';
    }

    return (out_path[0] != '\0');
}