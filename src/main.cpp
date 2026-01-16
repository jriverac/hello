
#include <Arduino.h>
#include <otaserver.h>
#include <kgfx.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <vector>
#include <time.h>

OTAServer otaserver;
KGFX ui;

// Open-Meteo API endpoint for 94804 (San Pablo, CA)
// Using past_hours=6 to get last 6 hours of data
const char* weatherUrl = "http://api.open-meteo.com/v1/forecast?latitude=37.9619&longitude=-122.3456&hourly=temperature_2m&temperature_unit=fahrenheit&timezone=America/Los_Angeles&past_hours=6&forecast_hours=0";

std::vector<float> temperatureData;

// Refresh interval (in milliseconds) - 15 minutes
const unsigned long REFRESH_INTERVAL = 15 * 60 * 1000; // 15 minutes
unsigned long lastRefreshTime = 0;

// Helper function: interpolate between two colors
uint16_t lerpColor(uint16_t color1, uint16_t color2, float t) {
  // Extract RGB components (565 format: RRRRRGGG GGGBBBBB)
  uint8_t r1 = (color1 >> 11) & 0x1F;
  uint8_t g1 = (color1 >> 5) & 0x3F;
  uint8_t b1 = color1 & 0x1F;

  uint8_t r2 = (color2 >> 11) & 0x1F;
  uint8_t g2 = (color2 >> 5) & 0x3F;
  uint8_t b2 = color2 & 0x1F;

  uint8_t r = r1 + t * (r2 - r1);
  uint8_t g = g1 + t * (g2 - g1);
  uint8_t b = b1 + t * (b2 - b1);

  return (r << 11) | (g << 5) | b;
}

// Get color based on temperature trend (red=cold, green=hot)
uint16_t getTempColor(float temp, float minTemp, float maxTemp) {
  if (maxTemp == minTemp) return 0x03E0; // Avoid division by zero - darker green

  float normalized = (temp - minTemp) / (maxTemp - minTemp);

  // Red (cold) to Darker Green (hot)
  uint16_t red = 0xF800;    // Pure red: RGB(31, 0, 0)
  uint16_t green = 0x03E0;  // Darker green: RGB(0, 31, 0) instead of RGB(0, 63, 0)

  return lerpColor(red, green, normalized);
}

// Catmull-Rom spline interpolation for smooth curves
float catmullRom(float p0, float p1, float p2, float p3, float t) {
  float t2 = t * t;
  float t3 = t2 * t;

  return 0.5f * (
    (2.0f * p1) +
    (-p0 + p2) * t +
    (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
    (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3
  );
}

void drawGradientChart() {
  if (temperatureData.size() < 2) return;

  TFT_eSPI_ext tft = ui.tft();

  float minTemp = *std::min_element(temperatureData.begin(), temperatureData.end());
  float maxTemp = *std::max_element(temperatureData.begin(), temperatureData.end());

  // Chart dimensions - chart zone: 40% of screen (96 pixels)
  // Reserve 10 pixels at top for padding, extend 20 pixels into banner zone at bottom
  const int chartX = 0;
  const int chartY = 48;  // Start after location zone (20% = 48px)
  const int chartWidth = 240;
  const int chartHeight = 86; // 96 - 10 pixels top padding
  const int chartDrawY = chartY + 10; // Actual drawing starts 10 pixels down

  int numPoints = temperatureData.size();

  // Olive green for fill (darker yellowish green)
  uint16_t oliveGreen = 0x5345; // RGB(10, 26, 5) - olive/dark yellowish green

  // Calculate Y positions for each data point
  // Use only 1/3 of height for more flattening: max at top, min at 1/3 down
  std::vector<float> yPositions;
  for (float temp : temperatureData) {
    float normalized = (maxTemp == minTemp) ? 0.5 : (temp - minTemp) / (maxTemp - minTemp);
    // Map: 0.0 (minTemp) -> 1/3 down from top, 1.0 (maxTemp) -> top of chart
    float y = chartDrawY + (chartHeight / 3.0) - (normalized * chartHeight / 3.0);
    yPositions.push_back(y);
  }

  // Draw smooth curve using Catmull-Rom splines
  for (int i = 0; i < numPoints - 1; i++) {
    // Use (numPoints - 1) to spread points across full width
    int x1 = chartX + (i * chartWidth) / (numPoints - 1);
    int x2 = chartX + ((i + 1) * chartWidth) / (numPoints - 1);

    // Get control points for spline (use edge clamping)
    float p0 = (i > 0) ? yPositions[i - 1] : yPositions[i];
    float p1 = yPositions[i];
    float p2 = yPositions[i + 1];
    float p3 = (i < numPoints - 2) ? yPositions[i + 2] : yPositions[i + 1];

    float t0 = (i > 0) ? temperatureData[i - 1] : temperatureData[i];
    float t1 = temperatureData[i];
    float t2 = temperatureData[i + 1];
    float t3 = (i < numPoints - 2) ? temperatureData[i + 2] : temperatureData[i + 1];

    // Draw smooth curve segment
    for (int x = x1; x < x2; x++) {
      float t = (float)(x - x1) / (x2 - x1);

      // Interpolate Y using Catmull-Rom spline
      float y = catmullRom(p0, p1, p2, p3, t);

      // Interpolate temperature for color
      float temp = catmullRom(t0, t1, t2, t3, t);
      uint16_t lineColor = getTempColor(temp, minTemp, maxTemp);

      // Make line brighter by increasing RGB components
      uint8_t r = ((lineColor >> 11) & 0x1F);
      uint8_t g = ((lineColor >> 5) & 0x3F);
      uint8_t b = (lineColor & 0x1F);

      // Boost brightness (add 8 to each channel, capped at max)
      r = (r + 8) > 31 ? 31 : (r + 8);
      g = (g + 16) > 63 ? 63 : (g + 16);
      b = (b + 8) > 31 ? 31 : (b + 8);

      uint16_t brightLineColor = (r << 11) | (g << 5) | b;

      // Draw consistent 5-pixel thick line (2 above, center, 2 below)
      for (int thickness = -2; thickness <= 2; thickness++) {
        int pixelY = (int)y + thickness;
        if (pixelY >= chartDrawY && pixelY < chartDrawY + chartHeight) {
          tft.drawPixel(x, pixelY, brightLineColor);
        }
      }

      // Fill below the line with olive green gradient (simulated translucency)
      // Fill to the bottom of chart zone
      const int fillEndY = chartY + 96; // Chart zone ends at y=144
      for (int fillY = (int)y + 3; fillY < fillEndY; fillY++) {
        float gradientT = (float)(fillY - y) / (fillEndY - y);

        // Blend olive green with black for gradient, with translucency simulation
        // Mix in some of the line color to create a translucent effect
        uint16_t blendColor = lerpColor(oliveGreen, lineColor, 0.3); // 30% line color
        uint16_t fillColor = lerpColor(blendColor, TFT_BLACK, gradientT);

        tft.drawPixel(x, fillY, fillColor);
      }
    }
  }

  // Draw vertical hour marker lines OVER the chart
  // Chart represents 6 hours, so 1 hour = 40 pixels
  uint16_t hourMarkColor = 0x2104; // Darker gray for hour marks (RGB 4, 8, 4)

  for (int hour = 0; hour <= 6; hour++) {
    int x = chartX + (hour * 40); // 40 pixels per hour
    if (x > chartWidth) continue; // Don't draw beyond chart width

    // Draw 1-pixel wide vertical line from top to bottom of chart zone
    for (int y = chartY; y < chartY + 96; y++) {
      tft.drawPixel(x, y, hourMarkColor);
    }
  }
}

void fetchTemperatureData() {
  Serial.println("Fetching weather data...");
  Serial.print("URL: ");
  Serial.println(weatherUrl);

  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.setTimeout(15000); // 15 second timeout

    Serial.println("Starting HTTP request...");
    http.begin(weatherUrl);

    int httpCode = http.GET();
    Serial.printf("HTTP Response code: %d\n", httpCode);

    if (httpCode == 200) {
      String payload = http.getString();
      Serial.printf("Received payload, length: %d bytes\n", payload.length());

      // Print first 200 chars of response for debugging
      Serial.println("Response preview:");
      Serial.println(payload.substring(0, 200));

      // Parse JSON
      DynamicJsonDocument doc(16384); // Increased to 16KB
      DeserializationError error = deserializeJson(doc, payload);

      if (!error) {
        Serial.println("JSON parsing successful");

        // Check if hourly data exists
        if (!doc["hourly"].isNull() && !doc["hourly"]["temperature_2m"].isNull()) {
          JsonArray temps = doc["hourly"]["temperature_2m"];
          Serial.printf("Found %d temperature values\n", temps.size());

          // Clear previous data
          temperatureData.clear();

          // Get all readings (API returns last 12 hours)
          for (int i = 0; i < temps.size(); i++) {
            float temp = temps[i];
            temperatureData.push_back(temp);
            Serial.printf("Hour %d: %.1f°F\n", i, temp);
          }

          Serial.printf("Collected %d temperature readings (last 6 hours)\n", temperatureData.size());
        } else {
          Serial.println("ERROR: hourly/temperature_2m not found in JSON");
          Serial.println("Full response:");
          Serial.println(payload);
        }
      } else {
        Serial.print("JSON parsing failed: ");
        Serial.println(error.c_str());
        Serial.println("Response was:");
        Serial.println(payload);
      }
    } else if (httpCode > 0) {
      Serial.printf("HTTP request failed, code: %d\n", httpCode);
      String response = http.getString();
      Serial.println("Error response:");
      Serial.println(response);
    } else {
      Serial.printf("HTTP request failed, error: %s\n", http.errorToString(httpCode).c_str());
    }

    http.end();
  } else {
    Serial.println("WiFi not connected");
  }
}

void displayTemperatureChart() {
  ui.clear();

  if (temperatureData.size() > 0) {
    // Calculate statistics
    float minTemp = *std::min_element(temperatureData.begin(), temperatureData.end());
    float maxTemp = *std::max_element(temperatureData.begin(), temperatureData.end());
    float currentTemp = temperatureData[temperatureData.size() - 1]; // Last reading
    float midTemp = (minTemp + maxTemp) / 2.0;

    // LOCATION ZONE (0-48px): Display location text centered vertically in zone
    ui.drawText("Richmond, CA", Arial_16, TFT_LIGHTGREY, 10, 15);

    // CHART ZONE (48-144px): Draw the gradient chart
    drawGradientChart();

    // BANNER ZONE (144-240px): Display current temperature in XX.XX F format
    char bannerTemp[20];
    sprintf(bannerTemp, "%.2f F", currentTemp);

    // Get color for current temp
    uint16_t currentColor = getTempColor(currentTemp, minTemp, maxTemp);

    // Center the large temperature text in banner zone (144-240 = 96px height)
    // Position: y = 144 + (96 - font_height) / 2 ≈ 180
    // ui.drawText(bannerTemp, Arial_28, currentColor, 50, 180);
    ui.drawText(bannerTemp, Arial_40_Bold, TFT_WHITE, 50, 180);

    Serial.println("Chart displayed successfully");
    Serial.printf("Current: %.2fF, Min: %.1fF, Max: %.1fF\n", currentTemp, minTemp, maxTemp);
  } else {
    // Display title
    ui.drawText("48h Temperature", Arial_16, TFT_WHITE, 10, 10);
    ui.drawText("94804 (San Pablo)", Arial_12, TFT_LIGHTGREY, 10, 30);

    // Show WiFi status on display
    char statusMsg[50];
    if (WiFi.status() == WL_CONNECTED) {
      sprintf(statusMsg, "WiFi: %s", WiFi.localIP().toString().c_str());
      ui.drawText(statusMsg, Arial_12, TFT_GREEN, 10, 50);
    } else {
      ui.drawText("WiFi: Not connected", Arial_12, TFT_RED, 10, 50);
    }

    ui.drawText("No data available", Arial_16, TFT_RED, 10, 100);

    // Show diagnostic info
    if (WiFi.status() != WL_CONNECTED) {
      ui.drawText("Check WiFi config", Arial_12, TFT_YELLOW, 10, 130);
    } else {
      ui.drawText("API request failed", Arial_12, TFT_YELLOW, 10, 130);
      ui.drawText("Check serial log", Arial_12, TFT_LIGHTGREY, 10, 150);
    }

    Serial.println("No temperature data to display");
    Serial.printf("WiFi status: %d\n", WiFi.status());
  }
}

void setup() {
  Serial.begin(460800);
  Serial.println("Starting Temperature Histogram App");

  otaserver.connectWiFi(); // DO NOT EDIT.
  otaserver.run(); // DO NOT EDIT

  ui.init();
  ui.clear();

  // Show loading message
  ui.drawText("Loading...", Arial_28, TFT_YELLOW, 50, 100);

  // Wait for WiFi to fully connect
  Serial.println("Waiting for WiFi connection...");
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi connected!");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());

    // Configure time zone for Pacific Time (PST/PDT)
    configTime(-8 * 3600, 3600, "pool.ntp.org", "time.nist.gov");
    Serial.println("Syncing time with NTP...");

    // Wait for time to be set
    int timeAttempts = 0;
    while (time(nullptr) < 100000 && timeAttempts < 20) {
      delay(500);
      Serial.print(".");
      timeAttempts++;
    }
    Serial.println();

    time_t now = time(nullptr);
    Serial.print("Current time: ");
    Serial.println(ctime(&now));

    // Fetch temperature data
    fetchTemperatureData();

    // Initialize refresh timer
    lastRefreshTime = millis();
    Serial.printf("Data will auto-refresh every %lu minutes\n", REFRESH_INTERVAL / 60000);
  } else {
    Serial.println("WiFi connection failed!");
  }

  // Display the chart
  displayTemperatureChart();

  Serial.println("Setup complete");
}

void loop() {
  if((WiFi.status() == WL_CONNECTED)) {
    otaserver.handle(); // DO NOT EDIT

    // Check if it's time to refresh data
    unsigned long currentTime = millis();
    if (currentTime - lastRefreshTime >= REFRESH_INTERVAL) {
      Serial.println("Auto-refreshing temperature data...");

      // Fetch new temperature data
      fetchTemperatureData();

      // Redraw the chart with new data
      displayTemperatureChart();

      // Update last refresh time
      lastRefreshTime = currentTime;

      Serial.printf("Next refresh in %lu minutes\n", REFRESH_INTERVAL / 60000);
    }
  }

  delay(1);
}
