#include "core_wifi.h"
#include <WiFi.h>
#include <WebServer.h>
#include "hal_button.h"
#include "hal_storage.h"

static WebServer server(80);
static bool s_running = false;
static fs::File uploadFile;
static bool s_upload_ok = false;

bool core_wifi_start(){
  if (s_running) return true;
  if (uploadFile) uploadFile.close();
  
  s_upload_ok = false;
  
  hal_button_set_paused(true);
  
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_AP);
  
  bool ok = WiFi.softAP("EInkReader_AP", "12345678");
  
  if(!ok){
    printf("WIFI 启动失败\n");
    WiFi.mode(WIFI_OFF);
    hal_button_set_paused(false);
    return false;
  }
  WiFi.setTxPower(WIFI_POWER_11dBm);

  printf("[WiFi] AP IP:%s \n", WiFi.softAPIP().toString().c_str());
  
  static bool s_routes_registered = false;
  if (!s_routes_registered){
    server.on("/",[](){
    const char* html =
    "<!DOCTYPE html><html><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Wi-Fi 传书</title></head><body>"
    "<h2>E-Ink 阅读器 Wi-Fi 传书</h2>"
    "<form method='POST' action='/upload' enctype='multipart/form-data'>"
    "<input type='file' name='book' accept='.txt,.epub,.ttf,.bin' required><br><br>"
    "<button type='submit'>上传到阅读器</button>"
    "</form></body></html>";
    server.send(200,"text/html; charset=utf-8", html);
    printf("收到网页请求\n");
  });

  server.on(
    "/upload", HTTP_POST,
    []() {
      if (s_upload_ok){
      server.send(200, "text/html; charset=utf-8",
                  "上传成功！<br><a href='/'>返回继续传书</a>");
      }else{
        server.send(500, "text/html; charset=utf-8",
                    "上传失败，请检查 SD 卡后重试。<br><a href='/'>返回</a>");
      }
      s_upload_ok = false;
    },
    []() {
      HTTPUpload& upload = server.upload();

      if (upload.status == UPLOAD_FILE_START) {
        if (uploadFile) uploadFile.close();
        s_upload_ok = false;

        String name = upload.filename;
        int pos = max(name.lastIndexOf('/'), name.lastIndexOf('\\'));
        if(pos >= 0){
          name = name.substring(pos+1);
        }
        if (name.length() == 0 || name == "." || name== ".."){
          printf("非法文件名，请重试\n");
          return;
        }

        String lower = name;
        lower.toLowerCase();
        String dir;
        if (lower.endsWith(".txt") || lower.endsWith(".epub")){
          dir = "/books/";
        }else if (lower.endsWith(".ttf") || lower.endsWith(".bin")){
          dir = "/fonts/";
        }else{
          printf("不支持该格式：%s\n",name.c_str());
          return;
        }

        String path = dir+name;
        printf("[WiFi] 开始接收: %s\n", path.c_str());
        uploadFile = hal_storage_open_write(path.c_str());
        if(uploadFile){
          s_upload_ok = true;
        }
        else {
          printf("[WiFi] 打开文件失败，请检查 SD 卡\n");
        }
      } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (uploadFile && s_upload_ok) {
          size_t written = uploadFile.write(upload.buf, upload.currentSize);
          if (written != upload.currentSize) {
            s_upload_ok = false;
            uploadFile.close();
            printf("写入失败\n");
          }
        }
      } else if (upload.status == UPLOAD_FILE_END) {
        if (uploadFile) {
          uploadFile.close();
          printf("[WiFi] 接收完成，大小: %u 字节\n", upload.totalSize);
        }
      }
        else if(upload.status == UPLOAD_FILE_ABORTED){
          s_upload_ok = false;
          if(uploadFile){
          uploadFile.close();
          }
          printf("上传被中断\n");
      }
    }
  );

  s_routes_registered = true;
  }
  
  server.begin();
  s_running = true;
  printf("WIFI 启动成功\n");
  return true;
}


void core_wifi_update(){
  if (!s_running) return;
  server.handleClient();
}


bool core_wifi_stop(){
  if(!s_running) return true;
  s_running = false; 
  if(uploadFile) uploadFile.close();
  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  hal_button_set_paused(false);
  printf("[WIFI] 已关闭\n");

  return true;
}