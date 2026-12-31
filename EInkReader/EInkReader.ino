#include "hal_button.h"
#include "hal_display.h"
#include "hal_storage.h"
#include "core_wifi.h"
#include "core_font.h"
#include "core_txt.h"
#include "ui_app.h"
#include "hal_power.h"


void setup(){
  printf("BOOT\n");
  hal_display_init();
  hal_power_init();
  if(!hal_power_is_wakeup_from_sleep()){
    hal_display_clear();
  }
  
  hal_storage_init();
  char saved_font[96] = "";
  bool font_ok = core_font_load_config(saved_font, sizeof(saved_font)) && core_font_init(saved_font);
  if (!font_ok) {
    font_ok = core_font_init("/fonts/kaiti_36.bin");
  }
  if(!font_ok){
    StorageEntry fonts[16];
    int n = hal_storage_list_dir("/fonts", fonts, 16);
    for(int i = 0; i< n; i++){
      char path[96];
      snprintf(path, sizeof(path),"/fonts/%s",fonts[i].name);
      if(core_font_init(path)){
        break;
      }
    }
  }
  ui_app_init();
  hal_button_init();
}



void loop(){
  ui_app_update();
}
