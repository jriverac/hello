# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

This is a PlatformIO-based ESP32 project (target: esp32dev) using the Arduino framework. It's a Kublet display application that connects to WiFi, enables OTA updates, and renders a real-time 6-hour temperature gradient chart for Richmond, CA (zip code 94804 area) using custom graphics rendering with TFT_eSPI.

## Project Goal

Display a visually rich temperature gradient chart showing the last 6 hours of temperature data for Richmond, CA on the Kublet device. Features include:
- Smooth Catmull-Rom spline interpolation for fluid curves
- Red-to-green color gradient based on temperature (cold to hot)
- Translucent olive-green fill beneath the curve
- Hourly vertical grid markers
- Large current temperature display in banner zone
- Auto-refresh every 15 minutes

## Build and Development Commands

```bash
# Build the project (ALWAYS use krate, not pio run directly)
krate build

# Build and upload via OTA (wireless - preferred method)
krate send <kublet-ip-address>

# Open serial monitor (baud rate: 460800)
krate monitor

# Install/update library dependencies
krate deps install
# OR
pio pkg install

# Clean build artifacts
pio run --target clean
```

## Architecture

### Core Components

1. **OTAServer** (kublet/OTAServer library)
   - Manages WiFi connectivity and over-the-air firmware updates
   - `otaserver.connectWiFi()` and `otaserver.run()` must be called in setup() - DO NOT EDIT these calls
   - `otaserver.handle()` must be called in loop() when WiFi is connected - DO NOT EDIT

2. **KGFX** (kublet/KGFX library)
   - Graphics abstraction layer over TFT_eSPI
   - Handles display initialization and text drawing operations
   - Main methods used:
     - `init()` - Initialize display
     - `clear()` - Clear screen
     - `drawText(text, font, color, x, y)` - Draw text at position
     - `tft()` - Access underlying TFT_eSPI instance for custom drawing
   - NOTE: This project uses custom pixel-level chart rendering via `tft()` instead of the built-in `drawChart()` method for advanced gradient effects

3. **TFT_eSPI** (bodmer/TFT_eSPI library)
   - Low-level display driver for TFT screens
   - Configuration is automatically managed by krate during build
   - Display: 240x240 pixels, ST7789 driver

4. **HTTPClient** (ESP32 built-in)
   - Makes HTTP requests to fetch weather data
   - Use `http.setTimeout()` to set request timeout
   - Use `http.begin(url)` and `http.GET()` for requests

5. **ArduinoJson** (bblanchon/ArduinoJson)
   - Parses JSON responses from weather API
   - Use `DynamicJsonDocument` with adequate buffer size (16KB for weather data)

### Project Structure

- `platformio.ini` - PlatformIO configuration with board settings and library dependencies
- `src/main.cpp` - Main application with weather fetching and chart display logic
- `.pio/` - Build artifacts and library dependencies (excluded from git)
- `.devcontainer/` - Docker devcontainer configuration for development

### Serial Communication

Serial baud rate is set to 460800 in both the code and platformio.ini monitor_speed configuration. All serial monitor operations should use this baud rate.

### Critical OTAServer Requirements

The OTAServer library calls in setup() and loop() have "DO NOT EDIT" comments. These are essential for the Kublet OTA update system to function correctly. When modifying code:
- Always preserve `otaserver.connectWiFi()` and `otaserver.run()` in setup()
- Always preserve the WiFi status check and `otaserver.handle()` in loop()

## Weather Data Integration

### API: Open-Meteo
- **Endpoint**: `http://api.open-meteo.com/v1/forecast`
- **No API key required** - completely free
- **Current Parameters**:
  - `latitude=37.9619&longitude=-122.3456` (Richmond, CA area - zip 94804)
  - `hourly=temperature_2m` - hourly temperature data
  - `temperature_unit=fahrenheit` - use Fahrenheit
  - `timezone=America/Los_Angeles` - Pacific timezone
  - `past_hours=6` - get last 6 hours of historical data
  - `forecast_hours=0` - no forecast, only historical data

### Data Flow
1. Wait for WiFi connection (up to 10 seconds)
2. Configure NTP time sync for Pacific timezone
3. Make HTTP GET request to Open-Meteo API (15-second timeout)
4. Parse JSON response with ArduinoJson (16KB buffer)
5. Extract `hourly.temperature_2m` array
6. Store 6-7 hourly readings in `std::vector<float> temperatureData`
7. Display using custom `drawGradientChart()` function with Catmull-Rom spline interpolation
8. Auto-refresh every 15 minutes (controlled by `REFRESH_INTERVAL` constant)

### Error Handling
- Check `WiFi.status() == WL_CONNECTED` before requests
- Verify HTTP response code is 200
- Check JSON parsing for errors with `deserializeJson()`
- Validate JSON structure has `hourly` and `temperature_2m` fields
- Display diagnostic messages on screen and serial monitor

## Display Layout

The 240x240 pixel display is divided into three vertical zones:

**Location Zone (y: 0-48px, 20% of screen)**
- Location text: "Richmond, CA" (Arial_16, light grey)
- Centered vertically at y=15

**Chart Zone (y: 48-144px, 40% of screen)**
- Custom gradient temperature chart (96px height)
- 10px top padding, starts drawing at y=58
- Features:
  - Smooth Catmull-Rom spline interpolated curve (5px thick line)
  - Dynamic color gradient: red (cold) → darker green (hot)
  - Translucent olive-green fill beneath curve with gradient to black
  - Vertical hourly grid markers (7 lines, 40px spacing = 1 hour each)
  - Chart extends 20px into banner zone for visual effect
- Temperature mapping: Uses only 1/3 of height for flatter appearance
  - Max temp → top of chart
  - Min temp → 1/3 down from top
  - Creates more gentle, readable curves

**Banner Zone (y: 144-240px, 40% of screen)**
- Large current temperature display (Arial_40_Bold, white)
- Format: "XX.XX F" (e.g., "54.23 F")
- Positioned at x=50, y=180 for vertical centering

### Custom Visualization Algorithms

1. **Catmull-Rom Spline Interpolation** ([main.cpp:54-65](src/main.cpp#L54-L65))
   - Produces smooth, continuous curves through all data points
   - Uses 4-point windowing with edge clamping
   - Interpolates both Y position and temperature values for seamless gradients

2. **Color Gradient System** ([main.cpp:42-52](src/main.cpp#L42-L52))
   - `getTempColor()`: Maps temperature to red-green spectrum
   - `lerpColor()`: Linear interpolation in RGB565 color space
   - Line brightness boost (+8 R, +16 G, +8 B) for visibility

3. **Translucent Fill Effect** ([main.cpp:148-158](src/main.cpp#L148-L158))
   - Blends olive green (RGB 10,26,5) with line color (30% mix)
   - Vertical gradient from blend color to black
   - Creates depth perception without alpha channel support

## Libraries Used

```ini
lib_deps =
    bodmer/TFT_eSPI@^2.5.0          # Display driver
    kublet/KGFX@^0.0.14             # Kublet graphics library
    kublet/OTAServer@^1.0.4         # OTA updates & WiFi
    bblanchon/ArduinoJson@^6.21.3   # JSON parsing
```

## Important Build Notes

### Always Use krate build
- **NEVER use `pio run` directly** - it won't auto-configure TFT_eSPI
- `krate build` automatically writes the correct `User_Setup.h` for the Kublet display
- This ensures proper ST7789 driver configuration and pin mappings

### Display Configuration (Auto-managed by krate)
When you run `krate build`, it automatically configures:
- ST7789 driver (240x240 BGR display)
- Correct GPIO pins (MOSI: 23, SCLK: 18, CS: 5, DC: 2, RST: 4, BL: 15)
- Required fonts and graphics libraries
- Configuration written to: `.pio/libdeps/esp32dev/TFT_eSPI/User_Setup.h`

### OTA Updates (Preferred Method)
- Use `krate send <ip>` for wireless firmware updates
- Much faster than USB flashing after initial setup
- Device must be on same WiFi network
- Set `export KUBLET_IP_ADDR=<ip>` to avoid typing IP repeatedly

## Development Workflow

### Standard Development Cycle
```bash
# 1. Edit src/main.cpp with changes
# 2. Build with krate (auto-configures display)
krate build

# 3. Flash wirelessly to device
krate send 192.168.1.100

# 4. Monitor serial output for debugging
krate monitor
```

### Debugging Tips
- Add `Serial.println()` statements liberally
- Monitor shows WiFi connection status and API responses
- Press reset button on Kublet to see full boot sequence
- Check for HTTP error codes and JSON parsing failures
- Display shows diagnostic messages when data fails to load

## Key Implementation Details

### Temperature Data Management
- **Data Storage**: `std::vector<float> temperatureData` stores 6-7 hourly readings
- **Refresh Cycle**: Auto-refresh every 15 minutes (`REFRESH_INTERVAL = 15 * 60 * 1000`)
- **Time Synchronization**: NTP sync with Pacific timezone (PST/PDT, UTC-8 + DST)
- **Error Recovery**: Displays diagnostic messages when data unavailable

### Custom Chart Rendering
- **Direct Pixel Manipulation**: Uses `tft.drawPixel()` for precise control
- **No Sprites**: Chart rendered directly to display buffer for memory efficiency
- **Performance**: Full chart redraw completes quickly due to optimized pixel operations
- **Chart Width Distribution**: Points distributed across full 240px width using `(numPoints - 1)` divisor

### Chart Coordinates and Spacing
- 6 hours of data = 7 data points (hour 0, 1, 2, 3, 4, 5, 6)
- Points spread evenly: x = 0, 40, 80, 120, 160, 200, 240
- Hour markers align with data points (40px = 1 hour)
- Spline interpolation fills space between points

## Memory Usage

Estimated build statistics:
- **RAM**: ~15-16% (50,000-52,000 bytes of 327,680 bytes)
- **Flash**: ~80-82% (1,050,000-1,075,000 bytes of 1,310,720 bytes)
- Custom rendering uses less memory than sprite-based approaches
- 16KB JSON buffer adequate for weather API responses

## Common Issues and Solutions

### "No data available" on display
1. Check WiFi connection status (displayed on screen)
2. Run `krate monitor` and press reset to see detailed logs
3. Verify HTTP response code is 200
4. Check JSON parsing errors in serial output

### Build fails with TFT_eSPI errors
- Always use `krate build`, not `pio run`
- Krate auto-generates the correct User_Setup.h

### Chart doesn't render or shows incorrectly
- Ensure temperature data vector has values (check serial output)
- Verify min/max calculations in `displayTemperatureChart()`
- Check that `drawGradientChart()` is being called
- Confirm data points are within valid ranges

### Colors look wrong on chart
- Verify RGB565 color format in `getTempColor()` and `lerpColor()`
- Check brightness boost calculations aren't overflowing
- Ensure olive green base color is correct (0x5345)

### Chart appears too compressed or stretched
- Temperature mapping uses 1/3 height compression for readability
- Adjust multiplier in Y-position calculation if needed ([main.cpp:89-96](src/main.cpp#L89-L96))
- Check chart coordinate constants (chartY, chartHeight, chartDrawY)

### OTA upload fails
- Verify device is on same WiFi network
- Check IP address is correct
- Ensure OTAServer is running (check serial output)
- Try USB upload first if device has no firmware

## Devcontainer Notes

A Docker devcontainer is configured in `.devcontainer/` with:
- Python 3.11 and PlatformIO
- ESP32 toolchain
- Serial communication tools (screen, minicom, picocom)
- USB device access (privileged mode)
- VS Code extensions: PlatformIO IDE, C++ tools

The devcontainer allows development without installing tools locally. ESP32 platform and libraries are installed via `postCreateCommand`.

## Technical Notes

### Why 6 Hours Instead of 48?
The project evolved from a 48-hour view to a 6-hour view for:
- More detailed, readable temperature curves
- Better visualization of recent trends
- Reduced API data requirements
- Faster chart rendering with fewer data points

### RGB565 Color Format
The ST7789 display uses 16-bit RGB565 color encoding:
- 5 bits red (0-31), 6 bits green (0-63), 5 bits blue (0-31)
- Format: `RRRRR GGGGGG BBBBB`
- Conversion: `color = (R << 11) | (G << 5) | B`
- Important for custom color gradients and blending

### Catmull-Rom vs Linear Interpolation
- Linear interpolation creates sharp angles at data points
- Catmull-Rom creates smooth, natural-looking curves
- Requires 4 control points (uses edge clamping for endpoints)
- More computationally expensive but visually superior

## Resources

- **Kublet Documentation**: https://developers.thekublet.com
- **Kublet Display API**: https://developers.thekublet.com/docs/display/api/
- **Open-Meteo API**: https://open-meteo.com
- **Open-Meteo API Docs**: https://open-meteo.com/en/docs
- **krate CLI**: https://github.com/kublet/krate
- **KGFX Library**: https://github.com/kublet/kgfx
- **TFT_eSPI Documentation**: https://github.com/Bodmer/TFT_eSPI
- **Catmull-Rom Splines**: https://en.wikipedia.org/wiki/Cubic_Hermite_spline#Catmull%E2%80%93Rom_spline
