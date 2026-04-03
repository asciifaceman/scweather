#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <math.h>

#include "app_config.h"
#include "weather_parser.h"

namespace
{

  WebServer server(WEB_SERVER_PORT);
  WeatherParser parser;
  SensorSnapshot snapshot;

  char serialFrameBuffer[WS5_FRAME_BUFFER_SIZE];
  size_t serialFrameLength = 0;
  unsigned long serialFrameOverflowCount = 0;
  unsigned long serialBytesReceived = 0;
  unsigned long serialPrintableBytesReceived = 0;
  unsigned long serialNonPrintableBytesReceived = 0;
  unsigned long serialIdleFlushCount = 0;
  unsigned long serialLastByteAtMs = 0;
  unsigned long activityLedOffAtMs = 0;
  bool accessPointMode = false;

  void setActivityLed(bool on)
  {
#if WS5_ACTIVITY_LED_PIN >= 0
    const int activeLevel = WS5_ACTIVITY_LED_ACTIVE_HIGH ? HIGH : LOW;
    const int inactiveLevel = WS5_ACTIVITY_LED_ACTIVE_HIGH ? LOW : HIGH;
    digitalWrite(WS5_ACTIVITY_LED_PIN, on ? activeLevel : inactiveLevel);
#else
    (void)on;
#endif
  }

  void initActivityLed()
  {
#if WS5_ACTIVITY_LED_PIN >= 0
    pinMode(WS5_ACTIVITY_LED_PIN, OUTPUT);
    setActivityLed(false);
#endif
  }

  void pulseActivityLed()
  {
#if WS5_ACTIVITY_LED_PIN >= 0
    setActivityLed(true);
    activityLedOffAtMs = millis() + WS5_ACTIVITY_LED_PULSE_MS;
#endif
  }

  void serviceActivityLed()
  {
#if WS5_ACTIVITY_LED_PIN >= 0
    if (activityLedOffAtMs > 0 && millis() >= activityLedOffAtMs)
    {
      setActivityLed(false);
      activityLedOffAtMs = 0;
    }
#endif
  }

  String escapeJson(const String &input)
  {
    String escaped;
    escaped.reserve(input.length() + 8);

    for (size_t index = 0; index < input.length(); ++index)
    {
      const char ch = input.charAt(index);
      if (ch == '"' || ch == '\\')
      {
        escaped += '\\';
      }
      if (ch == '\n')
      {
        escaped += "\\n";
        continue;
      }
      if (ch == '\r')
      {
        continue;
      }
      escaped += ch;
    }

    return escaped;
  }

  void appendMetric(String &body, const char *name, const char *type, float value)
  {
    body += "# TYPE ";
    body += name;
    body += ' ';
    body += type;
    body += '\n';
    body += name;
    body += ' ';
    body += String(value, 3);
    body += '\n';
  }

  void appendMetric(String &body, const char *name, const char *type, unsigned long value)
  {
    body += "# TYPE ";
    body += name;
    body += ' ';
    body += type;
    body += '\n';
    body += name;
    body += ' ';
    body += String(value);
    body += '\n';
  }

  void appendGaugeIfPresent(String &body, const char *name, bool present, float value)
  {
    if (!present)
    {
      return;
    }
    appendMetric(body, name, "gauge", value);
  }

  String formatWiFiMode()
  {
    return accessPointMode ? "fallback-ap" : "station";
  }

  String formatUptime()
  {
    return String(millis() / 1000UL);
  }

  bool readInternalTemperatureC(float &value)
  {
#if defined(ARDUINO_ARCH_ESP32)
    const float reading = temperatureRead();
    if (isnan(reading))
    {
      return false;
    }
    value = reading;
    return true;
#else
    (void)value;
    return false;
#endif
  }

  String currentBufferedFrame()
  {
    if (serialFrameLength == 0)
    {
      return "";
    }

    return String(serialFrameBuffer).substring(0, serialFrameLength);
  }

  String latestFrameForDisplay()
  {
    if (!snapshot.lastRawFrame.isEmpty())
    {
      return snapshot.lastRawFrame;
    }

    return currentBufferedFrame();
  }

  String renderHtml()
  {
    String html;
    html.reserve(7000);

    html += R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>SCWeather Control Panel</title>
  <style>
    :root {
      --bg: #eef6ea;
      --panel: #fbfff8;
      --panel-alt: #dcebd0;
      --text: #17301d;
      --muted: #52705b;
      --accent: #2f7a49;
      --accent-strong: #184c2d;
      --border: #b7cfb9;
      --warn: #8d6a13;
    }
    * { box-sizing: border-box; }
    body {
      margin: 0;
      font-family: "IBM Plex Sans", "Segoe UI", sans-serif;
      color: var(--text);
      background:
        radial-gradient(circle at top left, rgba(81, 141, 97, 0.18), transparent 25%),
        linear-gradient(160deg, #f4faee 0%, #dbead0 100%);
      min-height: 100vh;
    }
    .shell {
      max-width: 1100px;
      margin: 0 auto;
      padding: 24px;
    }
    .hero {
      background: linear-gradient(135deg, rgba(24, 76, 45, 0.95), rgba(47, 122, 73, 0.92));
      color: white;
      border-radius: 24px;
      padding: 24px;
      box-shadow: 0 20px 60px rgba(23, 48, 29, 0.18);
    }
    .hero h1 {
      margin: 0 0 8px;
      font-size: clamp(2rem, 4vw, 3rem);
      letter-spacing: -0.03em;
    }
    .hero p {
      margin: 0;
      color: rgba(255, 255, 255, 0.82);
    }
    .grid {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(180px, 1fr));
      gap: 16px;
      margin-top: 20px;
    }
    .card {
      background: rgba(251, 255, 248, 0.9);
      border: 1px solid rgba(255, 255, 255, 0.26);
      border-radius: 20px;
      padding: 18px;
      backdrop-filter: blur(10px);
      transform: translateY(8px);
      opacity: 0;
      animation: rise 500ms ease forwards;
    }
    .card:nth-child(2) { animation-delay: 80ms; }
    .card:nth-child(3) { animation-delay: 140ms; }
    .card:nth-child(4) { animation-delay: 200ms; }
    .card:nth-child(5) { animation-delay: 260ms; }
    .card:nth-child(6) { animation-delay: 320ms; }
    .label {
      font-size: 0.8rem;
      text-transform: uppercase;
      letter-spacing: 0.08em;
      color: var(--muted);
      margin-bottom: 10px;
    }
    .value {
      font-size: 2rem;
      font-weight: 700;
      letter-spacing: -0.04em;
    }
    .meta {
      margin-top: 18px;
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(260px, 1fr));
      gap: 16px;
    }
    .panel {
      background: var(--panel);
      border: 1px solid var(--border);
      border-radius: 20px;
      padding: 18px;
      box-shadow: 0 12px 36px rgba(23, 48, 29, 0.08);
    }
    .panel h2 {
      margin: 0 0 12px;
      font-size: 1rem;
      text-transform: uppercase;
      letter-spacing: 0.08em;
      color: var(--accent-strong);
    }
    code {
      display: block;
      white-space: pre-wrap;
      word-break: break-word;
      background: var(--panel-alt);
      border-radius: 12px;
      padding: 12px;
      font-size: 0.9rem;
    }
    .row {
      display: flex;
      justify-content: space-between;
      gap: 12px;
      padding: 8px 0;
      border-bottom: 1px solid #e5efe3;
    }
    .row:last-child { border-bottom: 0; }
    .status {
      display: inline-flex;
      align-items: center;
      gap: 8px;
      font-weight: 600;
    }
    .dot {
      width: 10px;
      height: 10px;
      border-radius: 999px;
      background: var(--accent);
      box-shadow: 0 0 0 6px rgba(47, 122, 73, 0.12);
    }
    .warn { color: var(--warn); }
    @keyframes rise {
      to {
        transform: translateY(0);
        opacity: 1;
      }
    }
  </style>
</head>
<body>
  <main class="shell">
    <section class="hero">
      <h1>SCWeather</h1>
      <p>ESP32 weather station bridge for WS5 serial telemetry, Prometheus scraping, and on-device observability.</p>
    </section>

    <section class="grid">
      <article class="card"><div class="label">Wind Dir</div><div class="value" id="windDirection">--</div></article>
      <article class="card"><div class="label">Wind Speed</div><div class="value" id="windSpeed">--</div></article>
      <article class="card"><div class="label">Light</div><div class="value" id="lux">--</div></article>
      <article class="card"><div class="label">Rainfall</div><div class="value" id="rainfall">--</div></article>
      <article class="card"><div class="label">Humidity</div><div class="value" id="humidity">--</div></article>
      <article class="card"><div class="label">Temperature</div><div class="value" id="temperature">--</div></article>
      <article class="card"><div class="label">Temperature (F)</div><div class="value" id="temperatureF">--</div></article>
      <article class="card"><div class="label">Pressure</div><div class="value" id="airPressure">--</div></article>
    </section>

    <section class="meta">
      <article class="panel">
        <h2>Device</h2>
        <div class="row"><span>Mode</span><span id="wifiMode">--</span></div>
        <div class="row"><span>IP</span><span id="ipAddress">--</span></div>
        <div class="row"><span>Uptime</span><span id="uptime">--</span></div>
        <div class="row"><span>Heap Free</span><span id="heapFree">--</span></div>
        <div class="row"><span>Heap Min</span><span id="heapMin">--</span></div>
        <div class="row"><span>Heap Total</span><span id="heapTotal">--</span></div>
        <div class="row"><span>Heap Max Alloc</span><span id="heapMaxAlloc">--</span></div>
        <div class="row"><span>Heap Used</span><span id="heapUsed">--</span></div>
        <div class="row"><span>Heap Used %</span><span id="heapUsedPercent">--</span></div>
        <div class="row"><span>ESP32 Temp</span><span id="espTempC">--</span></div>
        <div class="row"><span>ESP32 Temp (F)</span><span id="espTempF">--</span></div>
        <div class="row"><span>RSSI</span><span id="rssi">--</span></div>
      </article>

      <article class="panel">
        <h2>Parser</h2>
        <div class="row"><span>Frames Received</span><span id="framesReceived">--</span></div>
        <div class="row"><span>Frames Parsed</span><span id="framesParsed">--</span></div>
        <div class="row"><span>Parse Errors</span><span id="parseErrors">--</span></div>
        <div class="row"><span>Overflows</span><span id="frameOverflows">--</span></div>
        <div class="row"><span>Serial Bytes</span><span id="serialBytes">--</span></div>
        <div class="row"><span>Non-Printable Bytes</span><span id="serialNonPrintableBytes">--</span></div>
        <div class="row"><span>Buffered Chars</span><span id="bufferedChars">--</span></div>
        <div class="row"><span>Last Update Age</span><span id="lastUpdateAge">--</span></div>
      </article>

      <article class="panel">
        <h2>Latest Raw Frame</h2>
        <code id="lastFrame">Waiting for serial data...</code>
      </article>

      <article class="panel">
        <h2>Recent Parse Errors</h2>
        <code id="recentParseErrors">[]</code>
      </article>
    </section>
  </main>

  <script>
    const refreshMs = )HTML";
    html += String(WEB_REFRESH_INTERVAL_MS);
    html += R"HTML(;

    function formatValue(value, suffix) {
      if (value === null || value === undefined) return '--';
      return `${value}${suffix}`;
    }

    async function refresh() {
      const res = await fetch('/api/state');
      const state = await res.json();

      document.getElementById('windDirection').textContent = formatValue(state.windDirectionDeg, ' deg');
      document.getElementById('windSpeed').textContent = formatValue(state.windSpeedMs, ' m/s');
      document.getElementById('lux').textContent = formatValue(state.lux, ' lx');
      document.getElementById('rainfall').textContent = formatValue(state.rainfallMm, ' mm');
      document.getElementById('humidity').textContent = formatValue(state.humidityPct, ' %');
      document.getElementById('temperature').textContent = formatValue(state.temperatureC, ' C');
      document.getElementById('temperatureF').textContent = formatValue(state.temperatureF, ' F');
      document.getElementById('airPressure').textContent = formatValue(state.airPressureHpa, ' hPa');
      document.getElementById('wifiMode').textContent = state.wifiMode;
      document.getElementById('ipAddress').textContent = state.ipAddress;
      document.getElementById('uptime').textContent = `${state.uptimeSeconds}s`;
      document.getElementById('heapFree').textContent = `${state.freeHeapBytes} B`;
      document.getElementById('heapMin').textContent = `${state.minFreeHeapBytes} B`;
      document.getElementById('heapTotal').textContent = `${state.heapSizeBytes} B`;
      document.getElementById('heapMaxAlloc').textContent = `${state.maxAllocHeapBytes} B`;
      document.getElementById('heapUsed').textContent = `${state.usedHeapBytes} B`;
      document.getElementById('heapUsedPercent').textContent = `${state.usedHeapPercent} %`;
      document.getElementById('espTempC').textContent = formatValue(state.esp32InternalTemperatureC, ' C');
      document.getElementById('espTempF').textContent = formatValue(state.esp32InternalTemperatureF, ' F');
      document.getElementById('rssi').textContent = `${state.wifiRssiDbm} dBm`;
      document.getElementById('framesReceived').textContent = state.framesReceived;
      document.getElementById('framesParsed').textContent = state.framesParsed;
      document.getElementById('parseErrors').textContent = state.parseErrors;
      document.getElementById('frameOverflows').textContent = state.frameOverflowCount;
      document.getElementById('serialBytes').textContent = state.serialBytesReceived;
      document.getElementById('serialNonPrintableBytes').textContent = state.serialNonPrintableBytesReceived;
      document.getElementById('bufferedChars').textContent = state.serialBufferedChars;
      document.getElementById('lastUpdateAge').textContent = `${state.lastUpdateAgeSeconds}s`;
      document.getElementById('lastFrame').textContent = state.lastDisplayFrame || 'Waiting for serial data...';
      document.getElementById('recentParseErrors').textContent = (state.recentParseErrors || []).join('\n') || '[]';
    }

    refresh().catch(console.error);
    setInterval(() => refresh().catch(console.error), refreshMs);
  </script>
</body>
</html>)HTML";

    return html;
  }

  String buildJsonState()
  {
    String body;
    body.reserve(3072);

    const bool wifiConnected = WiFi.status() == WL_CONNECTED;
    const unsigned long uptimeSeconds = millis() / 1000UL;
    const unsigned long heapSizeBytes = ESP.getHeapSize();
    const unsigned long freeHeapBytes = ESP.getFreeHeap();
    const unsigned long minFreeHeapBytes = ESP.getMinFreeHeap();
    const unsigned long maxAllocHeapBytes = ESP.getMaxAllocHeap();
    const unsigned long usedHeapBytes = heapSizeBytes > freeHeapBytes ? heapSizeBytes - freeHeapBytes : 0UL;
    const float usedHeapPercent = heapSizeBytes > 0
                                      ? (static_cast<float>(usedHeapBytes) * 100.0f / static_cast<float>(heapSizeBytes))
                                      : 0.0f;
    float internalTempC = 0.0f;
    const bool hasInternalTemp = readInternalTemperatureC(internalTempC);
    const float internalTempF = hasInternalTemp ? (internalTempC * (9.0f / 5.0f)) + 32.0f : 0.0f;
    const unsigned long lastUpdateAgeSeconds = snapshot.lastFrameAtMs == 0
                                                   ? 0
                                                   : (millis() - snapshot.lastFrameAtMs) / 1000UL;

    String parseErrorsJson = "[";
    for (size_t index = 0; index < snapshot.recentParseErrorCount; ++index)
    {
      const size_t ringIndex =
          (snapshot.recentParseErrorNextIndex + SensorSnapshot::kRecentParseErrorCapacity - snapshot.recentParseErrorCount + index) %
          SensorSnapshot::kRecentParseErrorCapacity;

      if (index > 0)
      {
        parseErrorsJson += ',';
      }

      parseErrorsJson += "\"";
      parseErrorsJson += escapeJson(snapshot.recentParseErrors[ringIndex]);
      parseErrorsJson += "\"";
    }
    parseErrorsJson += "]";

    body += '{';
    body += "\"wifiMode\":\"" + formatWiFiMode() + "\",";
    body += "\"ipAddress\":\"" + (accessPointMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString()) + "\",";
    body += "\"uptimeSeconds\":" + String(uptimeSeconds) + ',';
    body += "\"heapSizeBytes\":" + String(heapSizeBytes) + ',';
    body += "\"freeHeapBytes\":" + String(freeHeapBytes) + ',';
    body += "\"minFreeHeapBytes\":" + String(minFreeHeapBytes) + ',';
    body += "\"maxAllocHeapBytes\":" + String(maxAllocHeapBytes) + ',';
    body += "\"usedHeapBytes\":" + String(usedHeapBytes) + ',';
    body += "\"usedHeapPercent\":" + String(usedHeapPercent, 1) + ',';
    body += "\"wifiConnected\":" + String(wifiConnected ? "true" : "false") + ',';
    body += "\"wifiRssiDbm\":" + String(wifiConnected ? WiFi.RSSI() : 0) + ',';
    body += "\"framesReceived\":" + String(snapshot.framesReceived) + ',';
    body += "\"framesParsed\":" + String(snapshot.framesParsed) + ',';
    body += "\"parseErrors\":" + String(snapshot.parseErrors) + ',';
    body += "\"frameOverflowCount\":" + String(serialFrameOverflowCount) + ',';
    body += "\"serialBytesReceived\":" + String(serialBytesReceived) + ',';
    body += "\"serialPrintableBytesReceived\":" + String(serialPrintableBytesReceived) + ',';
    body += "\"serialNonPrintableBytesReceived\":" + String(serialNonPrintableBytesReceived) + ',';
    body += "\"serialIdleFlushCount\":" + String(serialIdleFlushCount) + ',';
    body += "\"serialBufferedChars\":" + String(serialFrameLength) + ',';
    body += "\"lastUpdateAgeSeconds\":" + String(lastUpdateAgeSeconds) + ',';

    body += snapshot.hasWindDirectionDeg ? "\"windDirectionDeg\":" + String(snapshot.windDirectionDeg, 1) + ','
                                         : "\"windDirectionDeg\":null,";
    body += snapshot.hasWindSpeedMs ? "\"windSpeedMs\":" + String(snapshot.windSpeedMs, 2) + ','
                                    : "\"windSpeedMs\":null,";
    body += snapshot.hasLux ? "\"lux\":" + String(snapshot.lux, 1) + ',' : "\"lux\":null,";
    body += snapshot.hasRainfallMm ? "\"rainfallMm\":" + String(snapshot.rainfallMm, 2) + ','
                                   : "\"rainfallMm\":null,";
    body += snapshot.hasHumidityPct ? "\"humidityPct\":" + String(snapshot.humidityPct, 1) + ','
                                    : "\"humidityPct\":null,";
    body += snapshot.hasTemperatureC ? "\"temperatureC\":" + String(snapshot.temperatureC, 1) + ','
                                     : "\"temperatureC\":null,";
    body += snapshot.hasTemperatureF ? "\"temperatureF\":" + String(snapshot.temperatureF, 1) + ','
                                     : "\"temperatureF\":null,";
    body += snapshot.hasAirPressureHpa ? "\"airPressureHpa\":" + String(snapshot.airPressureHpa, 1) + ','
                                       : "\"airPressureHpa\":null,";
    body += snapshot.hasBatteryVolts ? "\"batteryVolts\":" + String(snapshot.batteryVolts, 2) + ','
                                     : "\"batteryVolts\":null,";
    body += hasInternalTemp ? "\"esp32InternalTemperatureC\":" + String(internalTempC, 1) + ','
                : "\"esp32InternalTemperatureC\":null,";
    body += hasInternalTemp ? "\"esp32InternalTemperatureF\":" + String(internalTempF, 1) + ','
                : "\"esp32InternalTemperatureF\":null,";
    body += "\"lastRawFrame\":\"" + escapeJson(snapshot.lastRawFrame) + "\",";
    body += "\"lastDisplayFrame\":\"" + escapeJson(latestFrameForDisplay()) + "\",";
    body += "\"recentParseErrors\":" + parseErrorsJson;
    body += '}';

    return body;
  }

  String buildPrometheusMetrics()
  {
    String body;
    body.reserve(2048);

    const bool wifiConnected = WiFi.status() == WL_CONNECTED;
    const unsigned long uptimeSeconds = millis() / 1000UL;
    const unsigned long heapSizeBytes = ESP.getHeapSize();
    const unsigned long freeHeapBytes = ESP.getFreeHeap();
    const unsigned long minFreeHeapBytes = ESP.getMinFreeHeap();
    const unsigned long maxAllocHeapBytes = ESP.getMaxAllocHeap();
    const unsigned long usedHeapBytes = heapSizeBytes > freeHeapBytes ? heapSizeBytes - freeHeapBytes : 0UL;
    const float usedHeapPercent = heapSizeBytes > 0
                                      ? (static_cast<float>(usedHeapBytes) * 100.0f / static_cast<float>(heapSizeBytes))
                                      : 0.0f;
    float internalTempC = 0.0f;
    const bool hasInternalTemp = readInternalTemperatureC(internalTempC);
    const float internalTempF = hasInternalTemp ? (internalTempC * (9.0f / 5.0f)) + 32.0f : 0.0f;
    const unsigned long lastUpdateAgeSeconds = snapshot.lastFrameAtMs == 0
                                                   ? 0
                                                   : (millis() - snapshot.lastFrameAtMs) / 1000UL;

    appendMetric(body, "esp32_uptime_seconds", "counter", uptimeSeconds);
    appendMetric(body, "esp32_heap_size_bytes", "gauge", heapSizeBytes);
    appendMetric(body, "esp32_free_heap_bytes", "gauge", freeHeapBytes);
    appendMetric(body, "esp32_min_free_heap_bytes", "gauge", minFreeHeapBytes);
    appendMetric(body, "esp32_max_alloc_heap_bytes", "gauge", maxAllocHeapBytes);
    appendMetric(body, "esp32_used_heap_bytes", "gauge", usedHeapBytes);
    appendMetric(body, "esp32_used_heap_percent", "gauge", usedHeapPercent);
    appendMetric(body, "esp32_cpu_frequency_mhz", "gauge", static_cast<unsigned long>(getCpuFrequencyMhz()));
    appendMetric(body, "esp32_wifi_connected", "gauge", wifiConnected ? 1UL : 0UL);
    appendMetric(body, "esp32_wifi_rssi_dbm", "gauge", wifiConnected ? static_cast<float>(WiFi.RSSI()) : 0.0f);
    appendGaugeIfPresent(body, "esp32_internal_temperature_celsius", hasInternalTemp, internalTempC);
    appendGaugeIfPresent(body, "esp32_internal_temperature_fahrenheit", hasInternalTemp, internalTempF);
    appendMetric(body, "scweather_frames_received_total", "counter", snapshot.framesReceived);
    appendMetric(body, "scweather_frames_parsed_total", "counter", snapshot.framesParsed);
    appendMetric(body, "scweather_parse_errors_total", "counter", snapshot.parseErrors);
    appendMetric(body, "scweather_frame_buffer_overflows_total", "counter", serialFrameOverflowCount);
    appendMetric(body, "scweather_serial_bytes_received_total", "counter", serialBytesReceived);
    appendMetric(body, "scweather_serial_printable_bytes_received_total", "counter", serialPrintableBytesReceived);
    appendMetric(body, "scweather_serial_non_printable_bytes_received_total", "counter", serialNonPrintableBytesReceived);
    appendMetric(body, "scweather_serial_idle_flush_total", "counter", serialIdleFlushCount);
    appendMetric(body, "scweather_serial_buffered_chars", "gauge", static_cast<unsigned long>(serialFrameLength));
    appendMetric(body, "scweather_last_update_age_seconds", "gauge", lastUpdateAgeSeconds);
    appendGaugeIfPresent(body, "scweather_wind_direction_degrees", snapshot.hasWindDirectionDeg, snapshot.windDirectionDeg);
    appendGaugeIfPresent(body, "scweather_wind_speed_meters_per_second", snapshot.hasWindSpeedMs, snapshot.windSpeedMs);
    appendGaugeIfPresent(body, "scweather_lux", snapshot.hasLux, snapshot.lux);
    appendGaugeIfPresent(body, "scweather_rainfall_millimeters", snapshot.hasRainfallMm, snapshot.rainfallMm);
    appendGaugeIfPresent(body, "scweather_humidity_percent", snapshot.hasHumidityPct, snapshot.humidityPct);
    appendGaugeIfPresent(body, "scweather_temperature_celsius", snapshot.hasTemperatureC, snapshot.temperatureC);
    appendGaugeIfPresent(body, "scweather_temperature_fahrenheit", snapshot.hasTemperatureF, snapshot.temperatureF);
    appendGaugeIfPresent(body, "scweather_air_pressure_hpa", snapshot.hasAirPressureHpa, snapshot.airPressureHpa);
    appendGaugeIfPresent(body, "scweather_battery_volts", snapshot.hasBatteryVolts, snapshot.batteryVolts);

    return body;
  }

  void handleRoot()
  {
    server.send(200, "text/html; charset=utf-8", renderHtml());
  }

  void handleState()
  {
    server.send(200, "application/json", buildJsonState());
  }

  void handleMetrics()
  {
    server.send(200, "text/plain; version=0.0.4", buildPrometheusMetrics());
  }

  void connectWiFi()
  {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(DEVICE_HOSTNAME);

    if (strlen(SCWIFI_SSID) == 0)
    {
      Serial.println("[wifi] no station credentials configured, starting fallback AP");
      accessPointMode = true;
      WiFi.mode(WIFI_AP);
      WiFi.softAP(FALLBACK_AP_SSID, FALLBACK_AP_PASSWORD);
      return;
    }

    Serial.printf("[wifi] connecting to %s\n", SCWIFI_SSID);
    WiFi.begin(SCWIFI_SSID, SCWIFI_PASSWORD);

    const unsigned long startedAt = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startedAt < WIFI_CONNECT_TIMEOUT_MS)
    {
      delay(250);
      Serial.print('.');
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED)
    {
      accessPointMode = false;
      Serial.printf("[wifi] connected: %s\n", WiFi.localIP().toString().c_str());
      return;
    }

    Serial.println("[wifi] station connection timed out, starting fallback AP");
    accessPointMode = true;
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(FALLBACK_AP_SSID, FALLBACK_AP_PASSWORD);
  }

  void setupWebServer()
  {
    server.on("/", HTTP_GET, handleRoot);
    server.on("/api/state", HTTP_GET, handleState);
    server.on("/metrics", HTTP_GET, handleMetrics);
    server.begin();

    Serial.println("[web] endpoints ready: /, /api/state, /metrics");
  }

  void processFrame(const char *frame)
  {
    const String line(frame);
    const bool parsed = parser.ingestLine(line, snapshot);
    pulseActivityLed();
    Serial.printf("[ws5] frame=%s parsed=%s\n", line.c_str(), parsed ? "true" : "false");
  }

  void flushBufferedFrame(const char *reason)
  {
    if (serialFrameLength == 0)
    {
      return;
    }

    serialFrameBuffer[serialFrameLength] = '\0';
    Serial.printf("[ws5] flushing buffered frame reason=%s len=%u\n", reason, static_cast<unsigned>(serialFrameLength));
    processFrame(serialFrameBuffer);
    serialFrameLength = 0;
  }

  void pollWeatherSerial()
  {
    while (Serial2.available() > 0)
    {
      const char ch = static_cast<char>(Serial2.read());
      serialBytesReceived++;
      serialLastByteAtMs = millis();

      if (ch == '\n' || ch == '\r')
      {
        flushBufferedFrame("newline");
        continue;
      }

      if (serialFrameLength >= WS5_FRAME_BUFFER_SIZE - 1)
      {
        serialFrameOverflowCount++;
        Serial.printf("[ws5] frame buffer overflow after %u chars\n", static_cast<unsigned>(serialFrameLength));
        serialFrameLength = 0;
        continue;
      }

      if (isPrintable(static_cast<unsigned char>(ch)))
      {
        serialFrameBuffer[serialFrameLength++] = ch;
        serialPrintableBytesReceived++;
      }
      else
      {
        serialNonPrintableBytesReceived++;
      }
    }

    if (serialFrameLength > 0 && serialLastByteAtMs > 0 && millis() - serialLastByteAtMs >= WS5_FRAME_IDLE_FLUSH_MS)
    {
      serialIdleFlushCount++;
      flushBufferedFrame("idle-timeout");
    }
  }

} // namespace

void setup()
{
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("[boot] scweather starting");
  Serial.printf("[boot] WS5 UART on RX=%d TX=%d baud=%d\n", WS5_UART_RX_PIN, WS5_UART_TX_PIN, WS5_UART_BAUD);
  Serial.printf("[boot] activity LED pin=%d pulse_ms=%lu\n", WS5_ACTIVITY_LED_PIN, WS5_ACTIVITY_LED_PULSE_MS);

  initActivityLed();

  Serial2.begin(WS5_UART_BAUD, SERIAL_8N1, WS5_UART_RX_PIN, WS5_UART_TX_PIN);

  connectWiFi();
  setupWebServer();
}

void loop()
{
  pollWeatherSerial();
  serviceActivityLed();
  server.handleClient();
  delay(5);
}
