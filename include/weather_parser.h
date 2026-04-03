#pragma once

#include <Arduino.h>

struct SensorSnapshot
{
  static constexpr size_t kRecentParseErrorCapacity = 5;

  bool hasWindDirectionDeg = false;
  bool hasWindSpeedMs = false;
  bool hasLux = false;
  bool hasRainfallMm = false;
  bool hasHumidityPct = false;
  bool hasTemperatureC = false;
  bool hasTemperatureF = false;
  bool hasBatteryVolts = false;
  bool hasAirPressureHpa = false;

  float windDirectionDeg = 0.0f;
  float windSpeedMs = 0.0f;
  float lux = 0.0f;
  float rainfallMm = 0.0f;
  float humidityPct = 0.0f;
  float temperatureC = 0.0f;
  float temperatureF = 0.0f;
  float batteryVolts = 0.0f;
  float airPressureHpa = 0.0f;

  String lastRawFrame;
  unsigned long lastFrameAtMs = 0;
  unsigned long framesReceived = 0;
  unsigned long framesParsed = 0;
  unsigned long parseErrors = 0;
  String recentParseErrors[kRecentParseErrorCapacity];
  size_t recentParseErrorCount = 0;
  size_t recentParseErrorNextIndex = 0;
};

class WeatherParser
{
public:
  bool ingestLine(const String &rawLine, SensorSnapshot &snapshot);

private:
  static bool isIgnorableFrame(const String &frame);
  static bool parseBh1750Frame(const String &frame, SensorSnapshot &snapshot);
  static bool parseBmp280Frame(const String &frame, SensorSnapshot &snapshot);
  static bool parseSht2xFrame(const String &frame, SensorSnapshot &snapshot);
  static bool parseSlashCompactFrame(const String &frame, SensorSnapshot &snapshot);
  static bool parseAprsWeatherFrame(const String &frame, SensorSnapshot &snapshot);
  static bool parseCompactWs5Frame(const String &frame, SensorSnapshot &snapshot);
  static bool parseCompactSegment(char key, const String &valueText, SensorSnapshot &snapshot);
  static void recordParseError(const String &frame, SensorSnapshot &snapshot);
  static String trimFrame(const String &rawLine);
  static bool parseLabeledToken(const String &token, SensorSnapshot &snapshot);
  static bool parsePositionalFrame(const String &frame, SensorSnapshot &snapshot);
  static String normalizeKey(const String &key);
  static bool parseNumericValue(const String &valueText, float &value);
  static bool parseIntegerValue(const String &valueText, long &value);
  static bool assignField(const String &key, float value, SensorSnapshot &snapshot);
};
