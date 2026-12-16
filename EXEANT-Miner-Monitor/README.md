# EXEANT MINER MONITOR 2.0

## Architecture
- ESP32-C3 Super Mini + 72x40 OLED: local status screen, Wi-Fi setup, web UI, restart endpoint and ArduinoOTA.
- Firebat T8 Plus (Windows): Python telemetry node, SQLite history, dashboard, CSV export, multi-miner list and optional Telegram alerts.
- AxeOS miners are queried directly at `http://MINER-IP/api/system/info`.

## Firebat setup (Windows)
1. Install Python 3.11+ from python.org and enable **Add Python to PATH**.
2. Copy `server.py`, `index.html` and `config.example.json` into one folder on Firebat.
3. Rename `config.example.json` to `config.json`.
4. Edit miner IPs and electricity price in `config.json`. Set `esp32_ip` to the ESP32's DHCP address if you want to use remote restart from the Firebat dashboard.
5. Open PowerShell in that folder and run:

```powershell
py -3 server.py
```

6. Find Firebat's LAN IPv4 address with `ipconfig`. Open `http://FIREBAT-IP:8787` from another device on the same LAN.
7. Keep the process running. For automatic startup, create a Windows Task Scheduler task triggered **At startup**, action `py -3 C:\\path\\to\\server.py`, start-in set to the project folder. Allow TCP 8787 in Windows Firewall for Private networks only.

The dashboard includes selectable history charts (hashrate, power, ASIC and VRM), daily energy/cost estimates, Telegram alerts, multi-miner management, CSV export, configuration backup and ESP32 restart. Set the ESP32 IP in the settings before using restart.\n\nThe service uses only Python standard-library modules. SQLite history is stored in `miner_history.sqlite3`. Default retention is 7 days and can be changed in the dashboard. The dashboard can add/remove miner entries, configure thresholds and export CSV.

## Telegram alerts
Create a Telegram bot with BotFather, obtain its token and your chat ID, then enter both in the dashboard settings. The token is stored locally in `config.json` on Firebat. Alerts include miner offline, hashrate drop and ASIC/VRM over-temperature. Alert repeats are throttled for 15 minutes per alert key.

## ESP32
- Local panel: `http://ESP32-IP/`
- Status JSON: `http://ESP32-IP/api/status`
- Configuration: `http://ESP32-IP/api/config`
- Restart endpoint: POST `/api/restart`
- OTA hostname: `EXEANT-MINER`, ArduinoOTA port 3232. OTA is available on the local network; do not expose it to the public internet. The Firebat dashboard can request a restart through `/api/restart` after its ESP32 IP is configured.
- OLED pages: overview, Gamma, LuckyAxe, network/IP, energy efficiency.

## Notes
- J/TH is calculated as total watts divided by total TH/s.
- Energy/day and daily PLN cost are estimates based on current power draw, not a measured energy meter.
- Keep the dashboard and OTA on a trusted LAN. Do not port-forward these services to the internet.
- The Firebat node and ESP32 are separate services: the 24h/7d history is stored on Firebat, not on the ESP32.
