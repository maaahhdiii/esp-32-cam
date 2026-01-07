# ESP32-CAM Spy Camera Utility

Simple, clean camera streaming utility with advanced controls.

## Features

- 📹 **Live MJPEG Stream** - Real-time camera feed
- 📐 **Resolution Control** - 10 resolution options (160x120 to 1600x1200)
- 🎨 **Quality Control** - Adjustable JPEG quality (0-63)
- 💡 **Flash LED Control** - Toggle flash light on/off
- 📱 **Responsive Web UI** - Works on phone, tablet, PC

## Quick Start

### 1. Configure WiFi
Edit `src/config.h`:
```cpp
#define WIFI_SSID "panda"        // Your WiFi name
#define WIFI_PASS "panda1234"    // Your WiFi password
```

### 2. Upload Firmware
```bash
cd SpyCam
platformio run --target upload
```

### 3. Upload Web Interface
```bash
platformio run --target uploadfs
```

### 4. Access Camera
- Check serial monitor for IP address
- Open browser: `http://192.168.x.x`

## Resolution Options 

| Name | Size | Use Case |
|------|------|----------|
| QQVGA | 160x120 | Fastest streaming |
| QVGA | 320x240 | Good for monitoring |
| VGA | 640x480 | **Default - Balanced** |
| XGA | 1024x768 | High detail |
| UXGA | 1600x1200 | Maximum quality |

## Controls

- **Resolution Dropdown**: Change camera resolution
- **Quality Slider**: 0 = best quality, 63 = lowest quality
- **Flash Button**: Toggle LED flash on/off

## Troubleshooting

### Camera init failed
- Check ribbon cable connection
- Verify board is AI-Thinker ESP32-CAM

### Can't connect to WiFi
- Verify SSID/password in config.h
- Ensure WiFi is 2.4GHz (not 5GHz)

### Stream not loading
- Check IP address in serial monitor
- Try different browser
- Lower resolution if stream is slow

## Performance Tips

- **For speed**: Use QVGA (320x240) + quality 20-30
- **For quality**: Use XGA (1024x768) + quality 5-10
- **Low bandwidth**: Use QVGA + quality 40-50

---

**Last Updated**: January 2026  
**Version**: 1.0
