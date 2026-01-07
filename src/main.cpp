#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <SPIFFS.h>
#include "esp_camera.h"
#include "esp_task_wdt.h"
#include "config.h"

// Camera pins for AI-Thinker ESP32-CAM
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

AsyncWebServer server(WEB_PORT);
bool flashState = false;

// Streaming optimization variables
static uint32_t streamFrameNumber = 0;
static uint32_t droppedFrames = 0;
static unsigned long lastAdaptiveCheck = 0;
#define ADAPTIVE_CHECK_INTERVAL 5000  // Check every 5 seconds

// Camera settings - OPTIMIZED FOR MAXIMUM FPS
framesize_t currentFrameSize = FRAMESIZE_QVGA;  // QVGA (320x240) for best FPS
int currentQuality = 12;  // Balanced quality for speed

bool initCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;  // 20MHz clock for stability
  config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size = currentFrameSize;
  config.jpeg_quality = currentQuality;
  config.fb_count = 3;  // Triple buffering for smoother streaming
  config.fb_location = CAMERA_FB_IN_PSRAM;  // Use PSRAM for frame buffers
  config.grab_mode = CAMERA_GRAB_LATEST;  // Always get latest frame
  
  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("❌ Camera init failed: 0x%x\n", err);
    return false;
  }
  
  // OPTIMIZE SENSOR FOR MAXIMUM FPS
  sensor_t * s = esp_camera_sensor_get();
  if (s) {
    s->set_framesize(s, currentFrameSize);
    s->set_quality(s, currentQuality);
    
    // Speed optimizations
    s->set_brightness(s, 0);     // 0 = default
    s->set_contrast(s, 0);       // 0 = default  
    s->set_saturation(s, -2);    // Reduce saturation for faster processing
    s->set_sharpness(s, -2);     // Reduce sharpness for speed
    s->set_denoise(s, 0);        // OFF for maximum speed
    s->set_special_effect(s, 0); // No effects
    
    s->set_whitebal(s, 1);       // Auto white balance ON
    s->set_awb_gain(s, 1);       // Auto gain ON
    s->set_wb_mode(s, 0);        // 0 = auto
    
    s->set_exposure_ctrl(s, 1);  // Auto exposure ON
    s->set_aec2(s, 1);           // Auto exposure algorithm ON
    s->set_ae_level(s, 0);       // 0 = default
    s->set_aec_value(s, 180);    // Faster processing (lower = faster)
    
    s->set_gain_ctrl(s, 1);      // Auto gain ON
    s->set_agc_gain(s, 0);       // 0 = default
    s->set_gainceiling(s, (gainceiling_t)0); // Gain ceiling
    
    // CRITICAL FPS OPTIMIZATIONS - Disable slow processing
    s->set_bpc(s, 0);            // Black pixel correction OFF (FASTER)
    s->set_wpc(s, 0);            // White pixel correction OFF (FASTER)
    s->set_raw_gma(s, 0);        // Gamma correction OFF (FASTER)
    s->set_lenc(s, 0);           // Lens correction OFF (FASTER)
    s->set_hmirror(s, 0);        // Horizontal mirror OFF
    s->set_vflip(s, 0);          // Vertical flip OFF
    s->set_dcw(s, 1);            // Downsample ON for better performance
    s->set_colorbar(s, 0);       // Test pattern OFF
  }
  
  Serial.println("✅ Camera initialized with FPS optimization");
  return true;
}

void setCameraResolution(framesize_t frameSize) {
  sensor_t * s = esp_camera_sensor_get();
  if (s) {
    s->set_framesize(s, frameSize);
    currentFrameSize = frameSize;
    Serial.printf("📷 Resolution changed to: %d\n", frameSize);
  }
}

void setCameraQuality(int quality) {
  sensor_t * s = esp_camera_sensor_get();
  if (s) {
    s->set_quality(s, quality);
    currentQuality = quality;
    Serial.printf("🎨 Quality changed to: %d\n", quality);
  }
}

void setFlash(bool state) {
  flashState = state;
  digitalWrite(FLASH_LED_PIN, state ? HIGH : LOW);
  Serial.printf("💡 Flash: %s\n", state ? "ON" : "OFF");
}

// Adaptive quality based on performance
void adaptiveQualityControl() {
  static unsigned long lastFrameTime = 0;
  static uint32_t lastFrameNumber = 0;
  
  unsigned long now = millis();
  if (now - lastAdaptiveCheck > ADAPTIVE_CHECK_INTERVAL) {
    uint32_t framesInPeriod = streamFrameNumber - lastFrameNumber;
    float actualFPS = (framesInPeriod * 1000.0) / ADAPTIVE_CHECK_INTERVAL;
    
    // If FPS is below 20 and quality is high, reduce quality
    if (actualFPS < 20.0 && currentQuality < 20) {
      currentQuality += 2;  // Lower quality (higher number)
      setCameraQuality(currentQuality);
      Serial.printf("📉 Adaptive: Quality reduced to %d for better FPS (%.1f FPS)\n", currentQuality, actualFPS);
    }
    // If FPS is good and quality is low, try increasing quality
    else if (actualFPS > 25.0 && currentQuality > 10) {
      currentQuality -= 1;  // Higher quality (lower number)
      setCameraQuality(currentQuality);
      Serial.printf("📈 Adaptive: Quality improved to %d (%.1f FPS)\n", currentQuality, actualFPS);
    }
    
    lastAdaptiveCheck = now;
    lastFrameNumber = streamFrameNumber;
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("\n\n🎥 ESP32-CAM Spy Camera Utility");
  Serial.println("================================");
  
  // CPU Core Optimization: ESP32 dual-core architecture
  // - Core 0: Protocol stack (WiFi, networking) - handled by system
  // - Core 1: Application code (camera, web server) - this code runs here
  // Arduino loop() runs on Core 1 by default which is optimal for camera operations
  Serial.printf("⚙️ Running on Core: %d\n", xPortGetCoreID());
  
  // Setup flash LED
  pinMode(FLASH_LED_PIN, OUTPUT);
  digitalWrite(FLASH_LED_PIN, LOW);
  
  // Initialize SPIFFS
  if (!SPIFFS.begin(true)) {
    Serial.println("❌ SPIFFS mount failed");
    return;
  }
  Serial.println("✅ SPIFFS mounted");
  
  // ========== DUAL-MODE WIFI: STA FIRST, AP FALLBACK ==========
  
  // Disable power saving for stability
  WiFi.setSleep(false);
  
  // Try STA mode first (connect to phone hotspot)
  Serial.println("\n📡 Attempting STA mode (connect to phone hotspot)...");
  Serial.printf("   SSID: %s\n", WIFI_STA_SSID);
  Serial.printf("   Desired IP: %s\n", STATIC_IP.toString().c_str());
  
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("pandaeye");  // Set hostname
  
  // Use static IP for router (faster connection, no DHCP delay)
  if (WiFi.config(STATIC_IP, GATEWAY, SUBNET, DNS)) {
    Serial.println("✅ Static IP configured: " + STATIC_IP.toString());
  } else {
    Serial.println("⚠️  Static IP failed, using DHCP");
  }
  
  // Optimize WiFi for router connection
  WiFi.setTxPower(WIFI_POWER_19_5dBm);  // Max TX power
  
  WiFi.begin(WIFI_STA_SSID, WIFI_STA_PASS);
  
  // Wait for connection (20 attempts = 10 seconds)
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    esp_task_wdt_reset();  // Feed watchdog
    attempts++;
  }
  
  IPAddress IP;
  
  if (WiFi.status() == WL_CONNECTED) {
    // STA MODE SUCCESS!
    IP = WiFi.localIP();
    Serial.println("\n✅ STA MODE: Connected to WiFi!");
    Serial.println("   📶 Mode: Station (STA)");
    Serial.printf("   📡 Connected to: %s\n", WIFI_STA_SSID);
    Serial.printf("   📍 IP Address: %s\n", IP.toString().c_str());
    Serial.printf("   🔗 Gateway: %s\n", WiFi.gatewayIP().toString().c_str());
    Serial.printf("   🌐 Hostname: %s\n", WiFi.getHostname());
    Serial.printf("   📊 Signal: %d dBm\n", WiFi.RSSI());
    
    Serial.println("\n🌐🌐🌐 USE THIS IP: http://" + IP.toString() + " 🌐🌐🌐");
    
    // Flash LED 2 times for STA mode
    pinMode(FLASH_LED_PIN, OUTPUT);
    for (int i = 0; i < 2; i++) {
      digitalWrite(FLASH_LED_PIN, HIGH);
      delay(300);
      digitalWrite(FLASH_LED_PIN, LOW);
      delay(300);
    }
  } else {
    // STA MODE FAILED - FALLBACK TO AP MODE
    Serial.println("\n❌ STA mode failed. Switching to AP mode (fallback)...");
    
    WiFi.mode(WIFI_AP);
    
    // Configure AP with stability settings
    WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASS, 6, 0, 4);
    
    // Configure static IP for AP
    IPAddress local_IP(192, 168, 4, 1);
    IPAddress gateway(192, 168, 4, 1);
    IPAddress subnet(255, 255, 255, 0);
    WiFi.softAPConfig(local_IP, gateway, subnet);
    
    // Set max TX power
    WiFi.setTxPower(WIFI_POWER_19_5dBm);
    
    delay(1000);
    
    IP = WiFi.softAPIP();
    Serial.println("\n✅ AP MODE: Access Point created!");
    Serial.println("   📶 Mode: Access Point (AP)");
    Serial.printf("   📡 SSID: %s\n", WIFI_AP_SSID);
    Serial.printf("   🔑 Password: %s\n", WIFI_AP_PASS);
    Serial.printf("   📍 IP Address: %s\n", IP.toString().c_str());
    Serial.println("   📱 Connect your phone to this WiFi first");
    Serial.println("\n🌐 Then open: http://" + IP.toString());
    
    // Flash LED 3 times for AP mode
    pinMode(FLASH_LED_PIN, OUTPUT);
    for (int i = 0; i < 3; i++) {
      digitalWrite(FLASH_LED_PIN, HIGH);
      delay(300);
      digitalWrite(FLASH_LED_PIN, LOW);
      delay(300);
    }
  }
  
  // Initialize camera
  if (!initCamera()) {
    Serial.println("❌ Camera initialization failed!");
    return;
  }
  
  // Web interface
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(SPIFFS, "/index.html", "text/html");
  });
  
  // Optimized Camera stream with proper MJPEG handling
  server.on("/stream", HTTP_GET, [](AsyncWebServerRequest *request){
    AsyncWebServerResponse *response = request->beginChunkedResponse("multipart/x-mixed-replace; boundary=frame", 
      [](uint8_t *buffer, size_t maxLen, size_t index) -> size_t {
        static unsigned long lastFrameTime = 0;
        
        // Frame rate limiting (max 30fps for stability)
        unsigned long now = millis();
        if (now - lastFrameTime < 33) {  // ~30fps
          delay(1);
          return RESPONSE_TRY_AGAIN;
        }
        
        camera_fb_t * fb = esp_camera_fb_get();
        if (!fb) {
          droppedFrames++;
          return RESPONSE_TRY_AGAIN;  // Retry on failure
        }
        
        // Check if buffer can fit frame + headers
        const char* boundary = "\r\n--frame\r\n";
        const char* contentType = "Content-Type: image/jpeg\r\n";
        char contentLength[64];
        snprintf(contentLength, sizeof(contentLength), "Content-Length: %u\r\n\r\n", fb->len);
        
        size_t headerLen = strlen(boundary) + strlen(contentType) + strlen(contentLength);
        size_t totalLen = headerLen + fb->len;
        
        if (totalLen > maxLen) {
          esp_camera_fb_return(fb);
          droppedFrames++;
          return 0;  // Frame too large
        }
        
        // Build and copy response
        size_t offset = 0;
        memcpy(buffer + offset, boundary, strlen(boundary));
        offset += strlen(boundary);
        memcpy(buffer + offset, contentType, strlen(contentType));
        offset += strlen(contentType);
        memcpy(buffer + offset, contentLength, strlen(contentLength));
        offset += strlen(contentLength);
        memcpy(buffer + offset, fb->buf, fb->len);
        offset += fb->len;
        
        // Update statistics
        streamFrameNumber++;
        lastFrameTime = now;
        
        esp_camera_fb_return(fb);
        return offset;
      });
    
    response->addHeader("Cache-Control", "no-cache, no-store, must-revalidate");
    response->addHeader("Pragma", "no-cache");
    response->addHeader("Expires", "0");
    response->addHeader("Access-Control-Allow-Origin", "*");
    response->addHeader("X-Framerate-Target", "30");
    request->send(response);
  });
  
  // Set resolution
  server.on("/resolution", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("value")) {
      int res = request->getParam("value")->value().toInt();
      setCameraResolution((framesize_t)res);
      request->send(200, "text/plain", "OK");
    } else {
      request->send(400, "text/plain", "Missing value");
    }
  });
  
  // Set quality
  server.on("/quality", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("value")) {
      int quality = request->getParam("value")->value().toInt();
      setCameraQuality(quality);
      request->send(200, "text/plain", "OK");
    } else {
      request->send(400, "text/plain", "Missing value");
    }
  });
  
  // Set brightness
  server.on("/brightness", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("value")) {
      int brightness = request->getParam("value")->value().toInt();
      sensor_t * s = esp_camera_sensor_get();
      if (s) {
        s->set_brightness(s, brightness);
        Serial.printf("💡 Brightness changed to: %d\n", brightness);
        request->send(200, "text/plain", "OK");
      } else {
        request->send(500, "text/plain", "Sensor error");
      }
    } else {
      request->send(400, "text/plain", "Missing value");
    }
  });
  
  // Toggle flash
  server.on("/flash", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("state")) {
      bool state = request->getParam("state")->value() == "1";
      setFlash(state);
      request->send(200, "text/plain", state ? "ON" : "OFF");
    } else {
      request->send(400, "text/plain", "Missing state");
    }
  });
  
  // Ultra-Performance Mode: QQVGA + Grayscale + Fast Compression
  server.on("/ultraperf", HTTP_GET, [](AsyncWebServerRequest *request){
    sensor_t *s = esp_camera_sensor_get();
    if (s) {
      // Set to QQVGA (160x120) for maximum speed
      currentFrameSize = FRAMESIZE_QQVGA;
      s->set_framesize(s, FRAMESIZE_QQVGA);
      
      // Enable grayscale (no color processing = MUCH faster)
      s->set_special_effect(s, 2); // Grayscale effect
      
      // Ultra-fast JPEG compression (lower quality = WAY faster)
      currentQuality = 30;  // Higher number = lower quality but MUCH faster
      s->set_quality(s, 30);
      
      // MAXIMUM SPEED OPTIMIZATIONS - Disable EVERYTHING slow
      s->set_denoise(s, 0);        // No denoising
      s->set_bpc(s, 0);            // No black pixel correction
      s->set_wpc(s, 0);            // No white pixel correction
      s->set_lenc(s, 0);           // No lens correction
      s->set_raw_gma(s, 0);        // No gamma correction
      s->set_dcw(s, 1);            // Downsize enable
      
      // Aggressive exposure for speed (less processing)
      s->set_exposure_ctrl(s, 1);  // Auto exposure
      s->set_gain_ctrl(s, 1);      // Auto gain
      s->set_aec2(s, 1);           // AEC DSP
      s->set_aec_value(s, 150);    // Very low = brighter & FASTEST
      s->set_agc_gain(s, 0);       // Minimum gain processing
      
      Serial.println("⚡ ULTRA-PERFORMANCE MODE ACTIVATED!");
      Serial.println("   Resolution: QQVGA (160x120)");
      Serial.println("   Color: Grayscale (no RGB processing)");
      Serial.println("   Quality: 30 (ultra-fast compression)");
      Serial.println("   ALL corrections disabled for MAX speed");
      Serial.println("   Target FPS: 40-50+ FPS");
      
      request->send(200, "text/plain", "Ultra-Performance: 40-50+ FPS target");
    } else {
      request->send(500, "text/plain", "Camera sensor error");
    }
  });
  
  // Get settings
  server.on("/settings", HTTP_GET, [](AsyncWebServerRequest *request){
    String json = "{";
    json += "\"resolution\":" + String(currentFrameSize) + ",";
    json += "\"quality\":" + String(currentQuality) + ",";
    json += "\"flash\":" + String(flashState ? "true" : "false");
    json += "}";
    request->send(200, "application/json", json);
  });
  
  // Streaming statistics
  server.on("/stats", HTTP_GET, [](AsyncWebServerRequest *request){
    size_t freeHeap = ESP.getFreeHeap();
    size_t freePsram = ESP.getFreePsram();
    size_t totalPsram = ESP.getPsramSize();
    String json = "{";
    json += "\"heap\":" + String(freeHeap) + ",";
    json += "\"psram\":" + String(freePsram) + ",";
    json += "\"psramTotal\":" + String(totalPsram) + ",";
    json += "\"uptime\":" + String(millis() / 1000) + ",";
    json += "\"frames\":" + String(streamFrameNumber) + ",";
    json += "\"dropped\":" + String(droppedFrames) + ",";
    json += "\"quality\":" + String(currentQuality);
    json += "}";
    request->send(200, "application/json", json);
  });
  
  server.begin();
  Serial.println("✅ Web server started");
  Serial.println("\n🌐 Access camera at: http://" + IP.toString());
  Serial.println("================================\n");
}

void loop() {
  // Adaptive quality control
  adaptiveQualityControl();
  
  // Monitor WiFi status
  static unsigned long lastCheck = 0;
  if (millis() - lastCheck > 30000) {  // Check every 30 seconds
    lastCheck = millis();
    
    if (WiFi.getMode() == WIFI_STA) {
      // STA mode - check connection status
      if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("📶 STA: Connected | IP: %s | Signal: %d dBm\n", 
                      WiFi.localIP().toString().c_str(), WiFi.RSSI());
      } else {
        Serial.println("⚠️  STA: Disconnected! Attempting reconnect...");
        WiFi.reconnect();
      }
    } else if (WiFi.getMode() == WIFI_AP) {
      // AP mode - show connected clients
      uint8_t stationCount = WiFi.softAPgetStationNum();
      Serial.printf("📡 AP: %d client(s) connected\n", stationCount);
    }
    
    // Keep WiFi power management disabled
    WiFi.setSleep(false);
  }
  
  delay(100);
}
