#include "core_font.h"
#include "hal_storage.h"
#include <string.h>
#include "hal_display.h"

static fs::File s_font_file;
static FontHeader s_header;
static uint16_t* s_index_table = nullptr;
static uint8_t* s_glyph_buf = nullptr;
static bool s_inited = false;
static uint8_t* s_adv_cache = nullptr;

static char s_font_path[96] = "";

static constexpr uint32_t CACHE_SLOTS = 2048;
static uint16_t* s_cache_tag = nullptr;
static uint8_t* s_cache_data = nullptr;
static const uint8_t* s_cur_glyph = nullptr;

bool core_font_init(const char* path){
  if(!path || path[0] == '\0'){
    return false;
  }
  
  if (s_inited){
    core_font_deinit();
  }

  s_font_file = hal_storage_open_read(path);
  if(!s_font_file){
    return false;
  }

  if(s_font_file.read(reinterpret_cast<uint8_t*>(&s_header), sizeof(FontHeader)) != sizeof(FontHeader)){
    core_font_deinit();
    return false;
  }

  if (memcmp(s_header.magic, "EFNT", 4)!= 0 || s_header.version != 1) {
    core_font_deinit();
    return false;
  }

  if (s_header.font_size == 0 || (s_header.font_size % 2) != 0 ||
    s_header.glyph_stride != 1 + s_header.font_size * (s_header.font_size / 2)) {
  core_font_deinit();
  return false;
}

  constexpr size_t INDEX_BYTES = 65536 *sizeof(uint16_t);
  s_index_table = static_cast<uint16_t*>(ps_malloc(INDEX_BYTES));
  if(!s_index_table){
    core_font_deinit();
    return false;
  }

  if (s_font_file.read(reinterpret_cast<uint8_t*>(s_index_table), INDEX_BYTES) != INDEX_BYTES) {
    core_font_deinit();
    return false;
  }

  s_glyph_buf = static_cast<uint8_t*>(malloc(s_header.glyph_stride));
    if (!s_glyph_buf) {
    core_font_deinit();
    return false;
  }

  s_cache_tag = static_cast<uint16_t*>(ps_malloc(CACHE_SLOTS*sizeof(uint16_t)));
  s_cache_data = static_cast<uint8_t*>(ps_malloc(CACHE_SLOTS*s_header.glyph_stride));
  if(s_cache_data && s_cache_tag){
    memset(s_cache_tag,0xFF,CACHE_SLOTS*sizeof(uint16_t));
  }else{
    if(s_cache_data){
      free(s_cache_data);
      s_cache_data = nullptr;
    }
    if(s_cache_tag){
      free(s_cache_tag);
      s_cache_tag = nullptr;
    }
  }

  s_adv_cache = static_cast<uint8_t*>(ps_malloc(65536));
  if (s_adv_cache) {
    memset(s_adv_cache, 0, 65536);
  }

  strncpy(s_font_path,path,sizeof(s_font_path)-1);
  s_font_path[sizeof(s_font_path) -1] = '\0';

  s_inited = true;
  return true;
}


void core_font_deinit() {
  if (s_font_file){
    s_font_file.close();
  }
  if(s_index_table){
    free(s_index_table);
    s_index_table = nullptr;
  }
  if (s_glyph_buf){
    free(s_glyph_buf);
    s_glyph_buf = nullptr;
  }
  if(s_cache_data){
    free(s_cache_data);
    s_cache_data = nullptr;
  }
  if(s_cache_tag){
    free(s_cache_tag);
    s_cache_tag = nullptr;
  }
  if (s_adv_cache) {
    free(s_adv_cache);
    s_adv_cache = nullptr;
  }
  s_cur_glyph = nullptr;
  memset(&s_header, 0, sizeof(s_header));
  s_font_path[0] = '\0';
  s_inited = false;
}

uint16_t core_font_get_size(){ 
  return s_inited ? s_header.font_size : 0;
}


static int load_glyph(uint16_t unicode, bool need_bitmap){
  if(!s_inited) return 0;

  uint16_t idx = s_index_table[unicode];
  if(idx == 0xFFFF){
     idx = s_index_table[0x25A1];
    if (idx == 0xFFFF) return 0;
  }
    uint32_t offset = 16U + 131072U + static_cast<uint32_t>(idx) * s_header.glyph_stride;
  if (!need_bitmap) {
  if (s_adv_cache && s_adv_cache[unicode] != 0) {
    return s_adv_cache[unicode];
  }
  if (unicode >= 0x4E00 && unicode <= 0x9FFF) {
    uint8_t adv = static_cast<uint8_t>(s_header.font_size);
    if (s_adv_cache) s_adv_cache[unicode] = adv;
    return adv;
  }
  if (s_cache_data && s_cache_tag) {
    uint32_t slot = idx & (CACHE_SLOTS - 1);
    if (s_cache_tag[slot] == idx) {
      uint8_t adv = s_cache_data[slot * s_header.glyph_stride];
      if (s_adv_cache) s_adv_cache[unicode] = adv;
      return adv;
    }
  }
  uint8_t adv = 0;
  if (s_font_file.seek(offset) && s_font_file.read(&adv, 1) == 1) {
    if (s_adv_cache) s_adv_cache[unicode] = adv;
    return adv;
  }
  return 0;
}
  
    if(s_cache_data && s_cache_tag){
    uint32_t slot = idx & (CACHE_SLOTS - 1);
    uint8_t* slot_ptr = s_cache_data + slot * s_header.glyph_stride;
    if(s_cache_tag[slot] == idx){
      s_cur_glyph = slot_ptr;
      return slot_ptr[0];
    }
    if(!s_font_file.seek(offset)){
      return 0;
    }
    if(s_font_file.read(slot_ptr,s_header.glyph_stride) != s_header.glyph_stride){
      s_cache_tag[slot] = 0xFFFF;
      return 0;
    }
    s_cache_tag[slot] = idx;
    s_cur_glyph = slot_ptr;
    return slot_ptr[0];
  }

  if (!s_font_file.seek(offset)) {
    return 0;
  }

  if(!need_bitmap){
    uint8_t adv = 0;
    if(s_font_file.read(&adv,1) != 1){
      return 0;
    }
    return adv;
  }

  if (s_font_file.read(s_glyph_buf, s_header.glyph_stride) != s_header.glyph_stride) {
    return 0;
  }
  s_cur_glyph = s_glyph_buf;
  return s_glyph_buf[0];
}

static void blit_glyph(int x, int y, uint8_t* fb){
  int size = s_header.font_size;
  int row_bytes = (size + 1) / 2;
  if(!s_cur_glyph) return;
  const uint8_t* bitmap = s_cur_glyph +1;
  static const uint8_t GRAY_LUT[16] = {
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x20, 0x50, 0x90, 0xC0, 0xFF, 0xFF
};

  for(int row = 0; row < size; row++){
    const uint8_t* row_ptr = bitmap + row * row_bytes;
    for (int col = 0; col <size; col +=2){
        uint8_t byte_val = row_ptr[col >> 1];

        uint8_t left = byte_val >> 4;
        uint8_t gl = GRAY_LUT[left];
        if (gl != 0xFF){
          epd_draw_pixel(x+col , y+row , gl, fb);
        }
        if (col +1 <size){
          uint8_t right = byte_val & 0x0F;
          uint8_t gr = GRAY_LUT[right];
          if (gr != 0xFF){
            epd_draw_pixel(x+col+1,y+row,gr,fb);
          }
        }
    }
  }
}

static bool is_no_line_start_punct(uint16_t cp) {
  switch (cp) {
    case 0xFF0C: // ，
    case 0x3002: // 。
    case 0xFF01: // ！
    case 0xFF1F: // ？
    case 0xFF1B: // ；
    case 0xFF1A: // ：
    case 0x3001: // 、
    case 0x201D: // ”
    case 0x2019: // ’
    case 0x300B: // 》
    case 0x3009: // 〉
    case 0x300F: // 』
    case 0x3011: // 】
    case 0xFF09: // ）
    case ',': case '.': case '!': case '?': case ';': case ':': case ')': case ']':
      return true;
    default:
      return false;
  }
}

int core_font_draw_char(int x, int y, uint16_t unicode, uint8_t* fb){
  int adv = load_glyph(unicode, fb != nullptr);
  if(adv > 0 && fb != nullptr){
    blit_glyph(x,y,fb);
  }

  return adv;
}

size_t core_font_draw_text(int x, int y, int max_w, int max_h, const char* utf8, uint8_t* fb){
  if (!s_inited || !utf8 || max_w <= 0 || max_h <= 0) return 0;
  int line_h = s_header.font_size + 12;
  int cur_x = x;
  int cur_y = y;
  size_t consumed = 0;

  if (s_header.font_size > max_h) return 0;

  while (utf8[consumed]!= '\0'){
    const uint8_t* p = reinterpret_cast<const uint8_t*>(utf8 +consumed);
    uint8_t b0 = p[0];
    uint16_t codepoint = 0;
    size_t char_len = 0;
    
    if(b0 < 0x80){
      codepoint = b0;
      char_len = 1;
    }else if((b0&0xE0) == 0xC0){
      if (p[1] == '\0') break;
      codepoint = ((b0 & 0x1F) << 6) | (p[1] & 0x3F);
      char_len = 2;
    }else if ((b0 & 0xF0) == 0xE0){
      if(p[1] == '\0' || p[2] == '\0') break;
      codepoint = ((b0 & 0x0F) << 12) | ((p[1]&0x3F) << 6) | (p[2]&0x3F);
      char_len = 3;
    }else if ((b0&0xF8) == 0xF0){
      if(p[1] == '\0' || p[2] == '\0' || p[3] == '\0') break;
      codepoint = 0x25A1;
      char_len = 4;
    }else{
      consumed += 1;
      continue;
    }

    if(codepoint == '\r'){
      consumed++;
      continue;
    }
    if(codepoint == '\n'){
      cur_x = x;
      cur_y += line_h;
      consumed++;
      if(cur_y + s_header.font_size > y+max_h) {
        break;
      }
      continue;
    }
  
 
  int adv = load_glyph(codepoint, fb != nullptr);
  if(cur_x > x && cur_x + adv > x + max_w){
    if (!(is_no_line_start_punct(codepoint) && cur_x + adv <= SCREEN_WIDTH - 4)) {
      cur_x = x;
      cur_y += line_h;
      if (cur_y + s_header.font_size > y + max_h) {
        break;
    }
  }
}

  if(fb != nullptr && adv > 0){
    blit_glyph(cur_x,cur_y,fb);
  }
  cur_x += adv;
  consumed += char_len;
  }
  return consumed;
}


const char* core_font_get_path() {
  return s_inited ? s_font_path : "";
}





