# EXEANT MINER MONITOR v1.0

Firmware for ESP32-C3 Super Mini OLED 0.42 inch (72x40, SSD1306), monitoring two AxeOS miners.

- Bitaxe Gamma 602: 192.168.1.119
- LuckyAxe B101: 192.168.1.160
- API: http://IP/api/system/info
- Refresh interval: 5 seconds
- Display pages: overview, Gamma, LuckyAxe, network
- BOOT short press: next page; long press: toggle auto pages
- First boot opens Wi-Fi setup AP EXEANT-MINER; connect and visit 192.168.4.1.

Build with PlatformIO: pio run -e esp32-c3-oled.
