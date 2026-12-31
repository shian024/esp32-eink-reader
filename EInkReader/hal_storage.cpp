#include "FS.h"
#include "hal_storage.h"
#include <SD_MMC.h>

#define PIN_SD_CLK 2
#define PIN_SD_CMD 38
#define PIN_SD_DAT0 1

static bool ensure_dir(const char* path){
  if (SD_MMC.exists(path)){
    return true;
  }
  return SD_MMC.mkdir(path);
}

bool hal_storage_init(){
  if (!SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_DAT0)) {
    printf("SD_MMC 引脚配置失败\n");
    return false;
  }

  if (!SD_MMC.begin("/sdcard",true)){
    printf("SD卡挂载失败\n");
    return false;
  }

  if (SD_MMC.cardType() == CARD_NONE){
    printf("未检测到SD卡\n");
    return false;
  }

  if (!ensure_dir("/books") || !ensure_dir("/fonts") || !ensure_dir("/bookmarks")){
    printf("创建书籍或字体目录失败\n");
    SD_MMC.end();
    return false;
  }

  printf("SD卡初始化成功容量: %llu MiB\n", SD_MMC.cardSize() / (1024 * 1024));
  return true;
}

fs::File hal_storage_open_read(const char* path){
  if (path == nullptr){
    return fs::File();
  }
  return SD_MMC.open(path, FILE_READ);
}

fs::File hal_storage_open_write(const char *path){
  if (path == nullptr){
    return fs::File();
  }
  return SD_MMC.open(path, FILE_WRITE);
}

bool hal_storage_file_exists(const char* path){
  if(path == nullptr){
    printf("未检测到该路径\n");
    return false;
  }
  return SD_MMC.exists(path);
}
int hal_storage_list_books(char names[][64], int max_count){
  if (names == nullptr || max_count <= 0){
    return 0;
  }
  fs::File dir = SD_MMC.open("/books");
  if (!dir || !dir.isDirectory()){
    return 0;
  }

  int count = 0;
  while (count < max_count){
    fs::File f = dir.openNextFile();
    if(!f){
      break;
    }
    if(f.isDirectory()){
      f.close();
      continue;
    }

    const char* raw_name = f.name();
    const char* slash = strrchr(raw_name, '/');
    const char* pure_name = (slash != nullptr) ? (slash + 1) : raw_name;

    const char* dot = strrchr(pure_name, '.');
    if (dot == nullptr || (strcasecmp(dot, ".txt") != 0 && strcasecmp(dot, ".epub") != 0)){
      f.close();
      continue;
    }
    
    strncpy(names[count],pure_name,63);
    names[count][63] = '\0';
    count++;

    f.close();
  }
  dir.close();
  return count;
}


int hal_storage_list_dir(const char* dir_path, StorageEntry* out, int max_count){
  if(dir_path == nullptr || dir_path[0] == '\0' || out == nullptr || max_count <= 0){
    return 0;
  }

  fs::File dir = SD_MMC.open(dir_path);
  if(!dir || !dir.isDirectory()){
    if(dir){
      dir.close();
    }
    return 0;
  }

  int count = 0;
  while (count<max_count){
    fs::File f = dir.openNextFile();
    if(!f){
      break;
    }

    if(!f.isDirectory()){
      const char* raw_name = f.name();
      if(raw_name != nullptr){
        const char* slash = strrchr(raw_name,'/');
        const char* base_name = slash ? (slash+1) : raw_name;

        if(base_name[0] != '\0'){
          size_t max_name_len = sizeof(out[count].name)-1;
          strncpy(out[count].name,base_name,max_name_len);
          out[count].name[max_name_len] = '\0';

          out[count].size = f.size();
          count++;
        }
      }
    }
    f.close();
  }
  dir.close();
  return count;
}

bool hal_storage_remove(const char* path){
  if(path == nullptr || path[0] == '\0') return false;
  return SD_MMC.remove(path);
}