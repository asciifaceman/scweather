#include "weather_parser.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

namespace
{

  bool isDelimiter(char value)
  {
    return value == ',' || value == ';' || value == '|' || isspace(static_cast<unsigned char>(value));
  }

  bool extractNumbers(const String &frame, float *values, size_t capacity, size_t &count)
  {
    count = 0;
    String current;

    for (size_t index = 0; index < frame.length(); ++index)
    {
      const char ch = frame.charAt(index);
      if ((ch >= '0' && ch <= '9') || ch == '-' || ch == '+' || ch == '.')
      {
        current += ch;
        continue;
      }

      if (!current.isEmpty())
      {
        if (count >= capacity)
        {
          return false;
        }
        values[count++] = current.toFloat();
        current = "";
      }
    }

    if (!current.isEmpty())
    {
      if (count >= capacity)
      {
        return false;
      }
      values[count++] = current.toFloat();
    }

    return count > 0;
  }

} // namespace

bool WeatherParser::ingestLine(const String &rawLine, SensorSnapshot &snapshot)
{
  const String frame = trimFrame(rawLine);
  if (frame.isEmpty())
  {
    return false;
  }

  snapshot.framesReceived++;

  if (isIgnorableFrame(frame))
  {
    return false;
  }

  bool parsedAnyField = false;

  parsedAnyField = parseBh1750Frame(frame, snapshot);
  if (!parsedAnyField)
  {
    parsedAnyField = parseAprsWeatherFrame(frame, snapshot);
  }

  if (!parsedAnyField)
  {
    parsedAnyField = parseBmp280Frame(frame, snapshot);
  }
  if (!parsedAnyField)
  {
    parsedAnyField = parseSht2xFrame(frame, snapshot);
  }
  if (!parsedAnyField)
  {
    parsedAnyField = parseSlashCompactFrame(frame, snapshot);
  }

  if (!parsedAnyField)
  {
    parsedAnyField = parseCompactWs5Frame(frame, snapshot);
  }

  String token;

  if (!parsedAnyField)
  {
    for (size_t index = 0; index <= frame.length(); ++index)
    {
      const char ch = index < frame.length() ? frame.charAt(index) : ',';
      if (index == frame.length() || isDelimiter(ch))
      {
        token.trim();
        if (!token.isEmpty())
        {
          parsedAnyField = parseLabeledToken(token, snapshot) || parsedAnyField;
        }
        token = "";
        continue;
      }
      token += ch;
    }
  }

  if (!parsedAnyField)
  {
    parsedAnyField = parsePositionalFrame(frame, snapshot);
  }

  if (parsedAnyField)
  {
    snapshot.framesParsed++;
    snapshot.lastRawFrame = frame;
    snapshot.lastFrameAtMs = millis();
  }
  else
  {
    snapshot.parseErrors++;
    recordParseError(frame, snapshot);
  }

  return parsedAnyField;
}

void WeatherParser::recordParseError(const String &frame, SensorSnapshot &snapshot)
{
  snapshot.recentParseErrors[snapshot.recentParseErrorNextIndex] = frame;
  snapshot.recentParseErrorNextIndex =
      (snapshot.recentParseErrorNextIndex + 1) % SensorSnapshot::kRecentParseErrorCapacity;

  if (snapshot.recentParseErrorCount < SensorSnapshot::kRecentParseErrorCapacity)
  {
    snapshot.recentParseErrorCount++;
  }
}

bool WeatherParser::isIgnorableFrame(const String &frame)
{
  if (frame.startsWith("BH1750:") && frame.indexOf("no link") >= 0)
  {
    return true;
  }

  bool onlyDecorative = true;
  for (size_t index = 0; index < frame.length(); ++index)
  {
    const char ch = frame.charAt(index);
    if (ch != '=' && !isspace(static_cast<unsigned char>(ch)))
    {
      onlyDecorative = false;
      break;
    }
  }

  return onlyDecorative && frame.length() > 0;
}

bool WeatherParser::parseBmp280Frame(const String &frame, SensorSnapshot &snapshot)
{
  if (!frame.startsWith("BMP280:"))
  {
    return false;
  }

  float temperatureC = 0.0f;
  float pressureHpa = 0.0f;
  if (sscanf(frame.c_str(), "BMP280: %f C %f Pa", &temperatureC, &pressureHpa) != 2)
  {
    return false;
  }

  snapshot.temperatureC = temperatureC;
  snapshot.hasTemperatureC = true;
  snapshot.temperatureF = (temperatureC * (9.0f / 5.0f)) + 32.0f;
  snapshot.hasTemperatureF = true;
  snapshot.airPressureHpa = pressureHpa;
  snapshot.hasAirPressureHpa = true;
  return true;
}

bool WeatherParser::parseBh1750Frame(const String &frame, SensorSnapshot &snapshot)
{
  if (!frame.startsWith("BH1750:"))
  {
    return false;
  }

  float lux = 0.0f;
  if (sscanf(frame.c_str(), "BH1750: %f", &lux) != 1)
  {
    return false;
  }

  snapshot.lux = lux;
  snapshot.hasLux = true;
  return true;
}

bool WeatherParser::parseSht2xFrame(const String &frame, SensorSnapshot &snapshot)
{
  if (!frame.startsWith("SHT2X"))
  {
    return false;
  }

  float temperatureC = 0.0f;
  float humidityPct = 0.0f;
  float temperatureF = 0.0f;
  if (sscanf(frame.c_str(), "SHT2X : %f C %f %% %f F", &temperatureC, &humidityPct, &temperatureF) != 3)
  {
    return false;
  }

  snapshot.temperatureC = temperatureC;
  snapshot.hasTemperatureC = true;
  snapshot.temperatureF = temperatureF;
  snapshot.hasTemperatureF = true;
  snapshot.humidityPct = humidityPct;
  snapshot.hasHumidityPct = true;
  return true;
}

bool WeatherParser::parseSlashCompactFrame(const String &frame, SensorSnapshot &snapshot)
{
  int directionValue = 0;
  int windSpeedTenth = 0;
  int gustTenth = 0;
  int temperatureF = 0;
  int rainTenth = 0;
  int pValue = 0;
  int humidity = 0;
  int pressureTenth = 0;

  const int parsedCount = sscanf(
      frame.c_str(),
      "%d/%dg%dt%dr%dp%dh%db%d",
      &directionValue,
      &windSpeedTenth,
      &gustTenth,
      &temperatureF,
      &rainTenth,
      &pValue,
      &humidity,
      &pressureTenth);

  if (parsedCount != 8)
  {
    return false;
  }

  if (directionValue >= 0 && directionValue <= 15)
  {
    snapshot.windDirectionDeg = static_cast<float>(directionValue) * 22.5f;
  }
  else
  {
    snapshot.windDirectionDeg = static_cast<float>(directionValue);
  }
  snapshot.hasWindDirectionDeg = true;

  snapshot.windSpeedMs = static_cast<float>(windSpeedTenth) / 10.0f;
  snapshot.hasWindSpeedMs = true;
  snapshot.rainfallMm = static_cast<float>(rainTenth) / 10.0f;
  snapshot.hasRainfallMm = true;

  snapshot.temperatureC = (static_cast<float>(temperatureF) - 32.0f) * (5.0f / 9.0f);
  snapshot.hasTemperatureC = true;
  snapshot.temperatureF = static_cast<float>(temperatureF);
  snapshot.hasTemperatureF = true;

  snapshot.humidityPct = static_cast<float>(humidity);
  snapshot.hasHumidityPct = true;

  snapshot.airPressureHpa = static_cast<float>(pressureTenth) / 10.0f;
  snapshot.hasAirPressureHpa = true;

  (void)gustTenth;
  (void)pValue;
  return true;
}

bool WeatherParser::parseAprsWeatherFrame(const String &frame, SensorSnapshot &snapshot)
{
  const int weatherMarkerIndex = frame.indexOf('_');
  if (weatherMarkerIndex < 0)
  {
    return false;
  }

  const String weatherPayload = frame.substring(weatherMarkerIndex + 1);
  return parseSlashCompactFrame(weatherPayload, snapshot);
}

bool WeatherParser::parseCompactWs5Frame(const String &frame, SensorSnapshot &snapshot)
{
  const int checksumMarkerIndex = frame.indexOf('*');
  if (checksumMarkerIndex < 0)
  {
    return false;
  }

  String payload = frame.substring(0, checksumMarkerIndex);
  payload.trim();
  if (payload.length() < 2 || payload.charAt(0) != 'A')
  {
    return false;
  }

  bool parsedAnyField = false;

  for (size_t index = 0; index < payload.length();)
  {
    const char key = payload.charAt(index);
    if (!isalpha(static_cast<unsigned char>(key)))
    {
      return false;
    }

    ++index;
    const size_t valueStart = index;
    while (index < payload.length() && !isalpha(static_cast<unsigned char>(payload.charAt(index))))
    {
      ++index;
    }

    String valueText = payload.substring(valueStart, index);
    valueText.trim();
    if (valueText.isEmpty())
    {
      continue;
    }

    parsedAnyField = parseCompactSegment(key, valueText, snapshot) || parsedAnyField;
  }

  return parsedAnyField;
}

bool WeatherParser::parseCompactSegment(char key, const String &valueText, SensorSnapshot &snapshot)
{
  float numericValue = 0.0f;
  long integerValue = 0;

  switch (key)
  {
  case 'A':
    // Wind direction ADC value (0-4095). Keep as raw lux-style channel for now.
    return true;

  case 'B':
    if (!parseIntegerValue(valueText, integerValue))
    {
      return false;
    }
    if (integerValue >= 0 && integerValue <= 15)
    {
      snapshot.windDirectionDeg = static_cast<float>(integerValue) * 22.5f;
    }
    else
    {
      snapshot.windDirectionDeg = static_cast<float>(integerValue);
    }
    snapshot.hasWindDirectionDeg = true;
    return true;

  case 'C':
    // Wind speed frequency in Hz. Not currently exposed as a dedicated field.
    return parseNumericValue(valueText, numericValue);

  case 'D':
    if (!parseNumericValue(valueText, numericValue))
    {
      return false;
    }
    snapshot.windSpeedMs = numericValue / 10.0f;
    snapshot.hasWindSpeedMs = true;
    return true;

  case 'E':
  case 'F':
    // Average and max wind speed channels are accepted but not separately stored yet.
    return parseNumericValue(valueText, numericValue);

  case 'G':
  case 'H':
    // Rain bucket counters are accepted but not separately stored yet.
    return parseNumericValue(valueText, numericValue);

  case 'I':
    if (!parseNumericValue(valueText, numericValue))
    {
      return false;
    }
    snapshot.rainfallMm = numericValue / 10.0f;
    snapshot.hasRainfallMm = true;
    return true;

  case 'J':
  case 'K':
    // Hour and 24h rain channels are accepted but not separately stored yet.
    return parseNumericValue(valueText, numericValue);

  case 'L':
    if (!parseNumericValue(valueText, numericValue))
    {
      return false;
    }
    snapshot.temperatureC = numericValue / 10.0f;
    snapshot.hasTemperatureC = true;
    snapshot.temperatureF = (snapshot.temperatureC * (9.0f / 5.0f)) + 32.0f;
    snapshot.hasTemperatureF = true;
    return true;

  case 'M':
    if (!parseNumericValue(valueText, numericValue))
    {
      return false;
    }
    snapshot.humidityPct = numericValue / 10.0f;
    snapshot.hasHumidityPct = true;
    return true;

  case 'N':
    if (!parseNumericValue(valueText, numericValue))
    {
      return false;
    }
    snapshot.airPressureHpa = numericValue / 10.0f;
    snapshot.hasAirPressureHpa = true;
    return true;

  case 'O':
    if (!parseNumericValue(valueText, numericValue))
    {
      // Some firmwares send placeholder dots when BH1750 is missing.
      return true;
    }
    snapshot.lux = numericValue;
    snapshot.hasLux = true;
    return true;

  default:
    return false;
  }
}

String WeatherParser::trimFrame(const String &rawLine)
{
  String frame = rawLine;
  frame.trim();
  return frame;
}

bool WeatherParser::parseLabeledToken(const String &token, SensorSnapshot &snapshot)
{
  const int separatorIndex = token.indexOf('=') >= 0 ? token.indexOf('=') : token.indexOf(':');
  if (separatorIndex < 1 || separatorIndex >= static_cast<int>(token.length()) - 1)
  {
    return false;
  }

  const String key = normalizeKey(token.substring(0, separatorIndex));
  const String valueText = token.substring(separatorIndex + 1);
  float value = 0.0f;
  if (!parseNumericValue(valueText, value))
  {
    return false;
  }

  return assignField(key, value, snapshot);
}

bool WeatherParser::parsePositionalFrame(const String &frame, SensorSnapshot &snapshot)
{
  float values[8] = {0.0f};
  size_t count = 0;
  if (!extractNumbers(frame, values, 8, count))
  {
    return false;
  }

  if (count < 5)
  {
    return false;
  }

  snapshot.windDirectionDeg = values[0];
  snapshot.hasWindDirectionDeg = true;
  snapshot.windSpeedMs = values[1];
  snapshot.hasWindSpeedMs = true;
  snapshot.lux = values[2];
  snapshot.hasLux = true;
  snapshot.rainfallMm = values[3];
  snapshot.hasRainfallMm = true;
  snapshot.humidityPct = values[4];
  snapshot.hasHumidityPct = true;

  if (count >= 6)
  {
    snapshot.temperatureC = values[5];
    snapshot.hasTemperatureC = true;
  }

  if (count >= 7)
  {
    snapshot.batteryVolts = values[6];
    snapshot.hasBatteryVolts = true;
  }

  return true;
}

String WeatherParser::normalizeKey(const String &key)
{
  String normalized;
  normalized.reserve(key.length());

  for (size_t index = 0; index < key.length(); ++index)
  {
    const char ch = key.charAt(index);
    if (isalnum(static_cast<unsigned char>(ch)))
    {
      normalized += static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    }
  }

  return normalized;
}

bool WeatherParser::parseNumericValue(const String &valueText, float &value)
{
  String filtered;
  filtered.reserve(valueText.length());

  for (size_t index = 0; index < valueText.length(); ++index)
  {
    const char ch = valueText.charAt(index);
    if ((ch >= '0' && ch <= '9') || ch == '-' || ch == '+' || ch == '.')
    {
      filtered += ch;
    }
    else if (!filtered.isEmpty())
    {
      break;
    }
  }

  if (filtered.isEmpty())
  {
    return false;
  }

  char *end = nullptr;
  value = strtof(filtered.c_str(), &end);
  return end != filtered.c_str();
}

bool WeatherParser::parseIntegerValue(const String &valueText, long &value)
{
  String filtered;
  filtered.reserve(valueText.length());

  for (size_t index = 0; index < valueText.length(); ++index)
  {
    const char ch = valueText.charAt(index);
    if ((ch >= '0' && ch <= '9') || ch == '-' || ch == '+')
    {
      filtered += ch;
    }
    else if (!filtered.isEmpty())
    {
      break;
    }
  }

  if (filtered.isEmpty())
  {
    return false;
  }

  char *end = nullptr;
  value = strtol(filtered.c_str(), &end, 10);
  return end != filtered.c_str();
}

bool WeatherParser::assignField(const String &key, float value, SensorSnapshot &snapshot)
{
  if (key == "wd" || key == "winddir" || key == "winddirection")
  {
    snapshot.windDirectionDeg = value;
    snapshot.hasWindDirectionDeg = true;
    return true;
  }

  if (key == "ws" || key == "windspeed" || key == "windspeedms")
  {
    snapshot.windSpeedMs = value;
    snapshot.hasWindSpeedMs = true;
    return true;
  }

  if (key == "lux" || key == "light" || key == "illumination")
  {
    snapshot.lux = value;
    snapshot.hasLux = true;
    return true;
  }

  if (key == "rain" || key == "rainfall" || key == "rainfallmm")
  {
    snapshot.rainfallMm = value;
    snapshot.hasRainfallMm = true;
    return true;
  }

  if (key == "hum" || key == "humidity" || key == "rh")
  {
    snapshot.humidityPct = value;
    snapshot.hasHumidityPct = true;
    return true;
  }

  if (key == "temp" || key == "temperature" || key == "temperaturec")
  {
    snapshot.temperatureC = value;
    snapshot.hasTemperatureC = true;
    return true;
  }

  if (key == "bat" || key == "batt" || key == "battery" || key == "vbat")
  {
    snapshot.batteryVolts = value;
    snapshot.hasBatteryVolts = true;
    return true;
  }

  return false;
}
