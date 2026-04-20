#include <Arduino.h>
#include <lvgl.h>
#include <TFT_eSPI.h>
#include "DHT.h"
#include "WiFi.h"
#include <HTTPClient.h>
#include "logoundip.h"
#include "logoaerosense.h"

#define DHTPIN 17
#define DHTTYPE DHT22
#define MQ7PIN 36
#define TFT_HOR_RES 480
#define TFT_VER_RES 320
#define BTN 15

TFT_eSPI tft = TFT_eSPI();
DHT dht(DHTPIN, DHTTYPE);

// BUFFER (AMAN)
#define DRAW_BUF_SIZE (TFT_HOR_RES * 10)
uint16_t draw_buf[DRAW_BUF_SIZE];

// WiFi
const char* ssid = "KOS DALAM";
const char* password = "Tanyabapakkos";

String serverName = "http://72.61.140.76/api/send-data";
WiFiClient espClient;

// ===== GLOBAL UI =====
lv_obj_t *splash_screen, *main_screen;
lv_obj_t *loading_bar;

lv_obj_t *arc_temp, *arc_hum, *arc_co2;
lv_obj_t *label_temp, *label_hum, *label_co2, *label_co2_status;

bool splash_done = false;
unsigned long splash_start = 0;
unsigned long lastUpdate = 0;
unsigned long lastWiFiCheck = 0;

// ===== LVGL FLUSH =====
void my_disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1,
                    lv_area_get_width(area),
                    lv_area_get_height(area));
  tft.pushColors((uint16_t *)px_map,
                 lv_area_get_width(area) * lv_area_get_height(area),
                 true);
  tft.endWrite();
  lv_display_flush_ready(disp);
}

uint32_t my_tick() { return millis(); }

const char* getCO2Status(int ppm) {
  if (ppm < 1000) return "BAIK";
  if (ppm < 2000) return "SEDANG";
  return "BURUK";
}

lv_color_t getCO2StatusColor(int ppm) {
  if (ppm < 1000) return lv_color_hex(0x00AA00);
  if (ppm < 2000) return lv_color_hex(0xE6B800);
  return lv_color_hex(0xCC0000);
}

// ===== SPLASH =====
void createSplashScreen() {
  splash_screen = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(splash_screen, lv_color_hex(0xFFFFFF), 0);

  lv_obj_t *label = lv_label_create(splash_screen);
  lv_label_set_text(label, "Aerosense");
  lv_obj_align(label, LV_ALIGN_CENTER, 0, -30);

  lv_obj_t *img1 = lv_image_create(splash_screen);
  lv_image_set_src(img1, &logoundip);
  lv_obj_align(img1, LV_ALIGN_RIGHT_MID, -5, -115);

  lv_obj_t *img2 = lv_image_create(splash_screen);
  lv_image_set_src(img2, &logoaerosense);
  lv_obj_align(img2, LV_ALIGN_RIGHT_MID, -80, -115);

  loading_bar = lv_bar_create(splash_screen);
  lv_obj_set_size(loading_bar, 200, 20);
  lv_obj_align(loading_bar, LV_ALIGN_CENTER, 0, 40);
  lv_bar_set_range(loading_bar, 0, 100);

  lv_screen_load(splash_screen);
  splash_start = millis();
}

// ===== MAIN SCREEN =====
void createMainScreen() {
  main_screen = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(main_screen, lv_color_hex(0xFFFFFF), 0);

  // ===== TEMPERATURE =====
  arc_temp = lv_arc_create(main_screen);
  lv_obj_set_size(arc_temp, 120, 120);
  lv_obj_align(arc_temp, LV_ALIGN_CENTER, 0, 0);
  lv_arc_set_range(arc_temp, 0, 50);

  label_temp = lv_label_create(main_screen);
  lv_label_set_text(label_temp, "0 C");
  lv_obj_align_to(label_temp, arc_temp, LV_ALIGN_CENTER, 0, 0);

  lv_obj_t *temp_text = lv_label_create(main_screen);
  lv_label_set_text(temp_text, "Temperature");
  lv_obj_align_to(temp_text, arc_temp, LV_ALIGN_OUT_BOTTOM_MID, 0, 10);

  // ===== HUMIDITY =====
  arc_hum = lv_arc_create(main_screen);
  lv_obj_set_size(arc_hum, 100, 100);
  lv_obj_align(arc_hum, LV_ALIGN_LEFT_MID, 30, 0);
  lv_arc_set_range(arc_hum, 0, 100);

  label_hum = lv_label_create(main_screen);
  lv_label_set_text(label_hum, "0%");
  lv_obj_align_to(label_hum, arc_hum, LV_ALIGN_CENTER, 0, 0);

  lv_obj_t *hum_text = lv_label_create(main_screen);
  lv_label_set_text(hum_text, "Humidity");
  lv_obj_align_to(hum_text, arc_hum, LV_ALIGN_OUT_BOTTOM_MID, 0, 10);

  // ===== CO2 =====
  arc_co2 = lv_arc_create(main_screen);
  lv_obj_set_size(arc_co2, 100, 100);
  lv_obj_align(arc_co2, LV_ALIGN_RIGHT_MID, -30, 0);
  lv_arc_set_range(arc_co2, 400, 5000);

  label_co2 = lv_label_create(main_screen);
  lv_label_set_text(label_co2, "400");
  lv_obj_align_to(label_co2, arc_co2, LV_ALIGN_CENTER, 0, 0);

  lv_obj_t *co2_text = lv_label_create(main_screen);
  lv_label_set_text(co2_text, "CO2");
  lv_obj_align_to(co2_text, arc_co2, LV_ALIGN_OUT_BOTTOM_MID, 0, 10);

  label_co2_status = lv_label_create(main_screen);
  lv_label_set_text(label_co2_status, "BAIK");
  lv_obj_set_style_text_color(label_co2_status, getCO2StatusColor(400), 0);
  lv_obj_align_to(label_co2_status, arc_co2, LV_ALIGN_OUT_BOTTOM_MID, 0, 28);

  lv_screen_load(main_screen);
}

// ===== SENSOR =====
void updateSensor() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  int mq = analogRead(MQ7PIN) / 10;
  if (mq < 400) mq = 400;
  if (mq > 5000) mq = 5000;
  const char* co2Status = getCO2Status(mq);
  lv_color_t co2Color = getCO2StatusColor(mq);

  // retry + filter
  if (isnan(h) || isnan(t) || t > 60 || t < 0) {
    Serial.println("Sensor error - retry...");
    delay(200);

    h = dht.readHumidity();
    t = dht.readTemperature();

    if (isnan(h) || isnan(t)) {
      Serial.println("Sensor FAILED");
      return;
    }
  }

  Serial.printf("Humidity: %.1f %%  Temp: %.1f °C  CO2: %d ppm (%s)\n", h, t, mq, co2Status);

  // ===== UPDATE UI =====
  lv_arc_set_value(arc_temp, t);
  lv_arc_set_value(arc_hum, h);
  lv_arc_set_value(arc_co2, mq);
  lv_obj_set_style_arc_color(arc_co2, co2Color, LV_PART_INDICATOR);

  char buf[32];

  snprintf(buf, sizeof(buf), "%.1f C", t);
  lv_label_set_text(label_temp, buf);

  snprintf(buf, sizeof(buf), "%.1f %%", h);
  lv_label_set_text(label_hum, buf);

  snprintf(buf, sizeof(buf), "%d", mq);
  lv_label_set_text(label_co2, buf);
  lv_label_set_text(label_co2_status, co2Status);
  lv_obj_set_style_text_color(label_co2_status, co2Color, 0);

  // ===== SEND SERVER =====
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(espClient, serverName);
    http.addHeader("Content-Type", "application/json");

    String jsonData = "[{\"Temp\":\"" + String(t,1) +
                      "\",\"Hum\":\"" + String(h,1) +
                      "\",\"CO2\":\"" + String(mq) + "\"}]";

    int code = http.POST(jsonData);
    Serial.print("HTTP Response: ");
    Serial.println(code);

    http.end();
  }
}

// ===== SETUP =====
void setup() {
  Serial.begin(115200);

  lv_init();
  tft.init();
  tft.setRotation(1);

  dht.begin();
  delay(2000);

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  pinMode(BTN, INPUT_PULLUP);

  lv_tick_set_cb(my_tick);

  lv_display_t *disp = lv_display_create(TFT_HOR_RES, TFT_VER_RES);
  lv_display_set_flush_cb(disp, my_disp_flush);
  lv_display_set_buffers(disp, draw_buf, NULL,
                         sizeof(draw_buf),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);

  createSplashScreen();
}

// ===== LOOP =====
void loop() {
  lv_timer_handler();

  if (!splash_done) {
    int progress = (millis() - splash_start) / 30;
    if (progress > 100) progress = 100;

    lv_bar_set_value(loading_bar, progress, LV_ANIM_ON);

    if (progress >= 100) {
      splash_done = true;
      createMainScreen();
    }
  }

  if (splash_done && millis() - lastUpdate > 5000) {
    updateSensor();
    lastUpdate = millis();
  }

  if (WiFi.status() != WL_CONNECTED &&
      millis() - lastWiFiCheck > 10000) {

    lastWiFiCheck = millis();
    WiFi.disconnect(true);
    delay(1000);
    WiFi.begin(ssid, password);
  }

  delay(5);
}
