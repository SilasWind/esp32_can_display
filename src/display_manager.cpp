#include "display_manager.h"
#include "image.h"

DisplayManager::DisplayManager() : tft(TFT_eSPI()) {
    centerDataMode = 0;  // Start with Speed
    brightness = 255;    // Default to 100%
    last_center_value = -999;
    last_center_mode = -1;  // Force initial draw
    last_trip_distance = -999;
    last_cruise_speed = -999;
    last_outside_temp = -999;
    last_fuel_level = -999;
    last_hours = -1;
    last_minutes = -1;
    
    // Menu system
    menuActive = false;
    menuSelection = 0;
    adjustingValue = false;
    adjustingTimeField = 0;
    tempHours = 0;
    tempMinutes = 0;
    timeSetMillis = 0;
    
    // Menu state tracking
    lastMenuSelection = -1;
    lastAdjustingValue = false;
    lastAdjustingTimeField = -1;
    lastTempHours = -1;
    lastTempMinutes = -1;
    lastBrightnessMenu = -1;
    menuNeedsRedraw = true;
}

void DisplayManager::begin() {
    // Initialize backlight PWM
    ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RESOLUTION);
    ledcAttachPin(TFT_LED_PIN, PWM_CHANNEL);
    ledcWrite(PWM_CHANNEL, brightness);  // Turn on at 100%
    
    Serial.println("✓ Backlight initialized");
    
    // Initialize display
    tft.init();
    tft.setRotation(0);  // Portrait mode
    tft.fillScreen(TFT_BLACK);
    
    // Welcome screen - centered
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(30, 200);
    tft.setFreeFont(&FreeSans12pt7b);
    tft.print("Volkswagen");
    tft.setCursor(5, 230);
    tft.print("Informationssystem");
    tft.setTextSize(1);
    tft.setCursor(80, 270);
    tft.print("Initialisierung...");
    
    delay(2000);
    
    // Draw initial screen
    tft.fillScreen(TFT_BLACK);
    drawStaticElements();
    
    Serial.println("✓ Display initialized (Golf 7 MFD style)");
}

void DisplayManager::setBrightness(int level) {
    // level is 0-100 (percentage)
    if (level < 0) level = 0;
    if (level > 100) level = 100;
    
    brightness = (level * 255) / 100;
    ledcWrite(PWM_CHANNEL, brightness);
    
    Serial.printf("Brightness set to %d%% (%d/255)\n", level, brightness);
}

void DisplayManager::backlightOn() {
    setBrightness(100);
}

void DisplayManager::backlightOff() {
    ledcWrite(PWM_CHANNEL, 0);
    Serial.println("Backlight off");
}

void DisplayManager::update(VehicleData &data) {
    if (menuActive) {
        drawMenu();
    } else {
        // Golf 7 MFD style - single screen with cycling center data
        drawTime();
        drawCenterData(data);
        drawOutsideTemp(data);
        drawCruiseControl(data);
        drawTripOdometer(data);
    }
}

void DisplayManager::drawStaticElements() {
    // Golf 7 MFD style - minimal static elements
    // Display is 320x480 in portrait mode
    
    // Draw horizontal divider lines with padding
    tft.drawFastHLine(10, 70, 300, TFT_DARKGREY);   // Below time
    tft.drawFastHLine(10, 385, 300, TFT_DARKGREY);  // Above bottom info
    tft.drawFastHLine(10, 435, 300, TFT_DARKGREY);  // Between outside temp and bottom row
}

// Golf 7 MFD style layout functions

void DisplayManager::drawTime() {
    // Top left: Current time (HH:MM)
    // Using millis() / 1000 for now - could get from CAN or RTC later
    unsigned long seconds = (millis() + timeSetMillis) / 1000;
    int hours = (seconds / 3600) % 24;
    int minutes = (seconds / 60) % 60;
    
    if (hours != last_hours || minutes != last_minutes) {
        // Clear time area - larger area to ensure no leftovers
        tft.fillRect(10, 10, 120, 50, TFT_BLACK);
        
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setCursor(20, 45);
        tft.printf("%02d:%02d", hours, minutes);
        
        last_hours = hours;
        last_minutes = minutes;
    }
}

void DisplayManager::drawCenterData(VehicleData &data) {
    // Center: Large data readout (cycles with MENU UP/DOWN)
    float value = 0;
    const char* label = "";
    const char* unit = "";
    uint16_t color = TFT_WHITE;  // Always white
    
    switch(centerDataMode) {
        case 0:  // Speed
            value = data.speed;
            label = "Geschwindigkeit";
            unit = "km/h";
            break;
        case 1:  // RPM
            value = data.rpm;
            label = "Drehzahl";
            unit = "";
            break;
        case 2:  // Instant consumption
            value = data.instant_consumption;
            label = "Momentan";
            unit = data.instant_consumption < 0 ? "l/h" : "l/100km";
            if (value < 0) value = -value;  // Show positive value
            break;
        case 3:  // Average consumption
            value = data.average_consumption;
            label = "Durchschnitt";
            unit = "l/100km";
            break;
        case 4:  // Coolant temp
            value = data.coolant_temp;
            label = "Kuhlmittel";
            unit = "°C";
            break;
        case 5:  // Distance to empty
            value = data.distance_to_empty;
            label = "Reichweite";
            unit = "km";
            break;
    }
    
    // Check if value changed significantly or mode changed
    bool modeChanged = (centerDataMode != last_center_mode);
    bool valueChanged = abs(value - last_center_value) > 0.5;  // Higher threshold to reduce flickering
    bool fuelChanged = (centerDataMode == 5) && (abs(data.fuel_level - last_fuel_level) > 0.5);
    
    if (modeChanged || valueChanged || fuelChanged) {
        // Only clear if mode changed (different label/unit)
        if (modeChanged) {
            tft.fillRect(10, 75, 300, 305, TFT_BLACK);  // Clear entire center area with padding
        }
        
        // Draw label (small, top) - only if mode changed
        if (modeChanged) {
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(TFT_WHITE, TFT_BLACK);
            tft.setTextDatum(TC_DATUM);  // Top-center alignment
            tft.drawString(label, 160, 110);  // Centered at x=160 (half of 320)
        }
        
        // Clear just the value area (not the whole center)
        if (!modeChanged) {
            tft.fillRect(10, 150, 300, 130, TFT_BLACK);  // Clear area - doesn't overlap units at y=300
        }
        
        // Draw value (large, center) - using text size 2 for good size without pixelation
        tft.setFreeFont(&FreeSans24pt7b);
        tft.setTextSize(2);  // 2x size - good balance
        tft.setTextColor(TFT_WHITE, TFT_BLACK);  // Always white
        tft.setTextDatum(MC_DATUM);  // Middle-center alignment
        
        char valueStr[10];
        if (centerDataMode == 0 || centerDataMode == 1 || centerDataMode == 5) {
            sprintf(valueStr, "%.0f", value);  // Speed, RPM, DTE - no decimals
        } else {
            sprintf(valueStr, "%.1f", value);  // Others - 1 decimal
        }
        tft.drawString(valueStr, 160, 215);  // Centered, positioned to not overlap units
        tft.setTextSize(1);  // Reset to normal size
        
        // Draw unit (small, below value) - only if mode changed
        if (modeChanged) {
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(TFT_WHITE, TFT_BLACK);
            tft.setTextDatum(TC_DATUM);  // Top-center alignment
            tft.drawString(unit, 160, 300);  // Centered
        }
        
        // For distance to empty, also show fuel level
        if (centerDataMode == 5 && (modeChanged || fuelChanged)) {
            tft.fillRect(80, 330, 160, 30, TFT_BLACK);  // Clear fuel level area
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
            tft.setTextDatum(TC_DATUM);
            char fuelStr[20];
            sprintf(fuelStr, "%.1f L", data.fuel_level);
            tft.drawString(fuelStr, 160, 330);
            last_fuel_level = data.fuel_level;
        }
        
        // Reset text datum to default (top-left)
        tft.setTextDatum(TL_DATUM);
        
        last_center_value = value;
        last_center_mode = centerDataMode;
    }
}

void DisplayManager::drawOutsideTemp(VehicleData &data) {
    // Below center: Outside temperature
    float outside_temp = data.outside_temp;
    
    if (outside_temp != last_outside_temp) {
        tft.fillRect(110, 390, 100, 35, TFT_BLACK);  // Centered clear area
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextDatum(TC_DATUM);  // Top-center alignment
        
        char tempStr[15];
        sprintf(tempStr, "%.1f°C", outside_temp);
        tft.drawString(tempStr, 165, 400);  // Centered and moved up
        tft.setTextDatum(TL_DATUM);  // Reset to top-left
        
        last_outside_temp = outside_temp;
    }
}

void DisplayManager::drawCruiseControl(VehicleData &data) {
    // Bottom left: Cruise control speed
    float cruise_speed = data.cruise_set_speed;
    
    if (cruise_speed != last_cruise_speed) {
        tft.fillRect(20, 443, 140, 35, TFT_BLACK);
        
        // Draw cruise control icon from image
        int iconX = 20;
        int iconY = 448;
        // Use original image size (211x173 is too large, but we'll scale it down)
        int scaledWidth = 25;
        int scaledHeight = 20;
        
        // Convert RGB888 to RGB565 and draw
        // For simplicity, we'll just draw the first portion of the image
        // Note: This is a simple approach - ideally you'd want proper scaling
        uint16_t color = cruise_speed > 0 ? TFT_WHITE : TFT_DARKGREY;
        
        // Just draw a simple representation for now since the image is RGB888 format
        // and would need conversion to RGB565
        // TODO: Convert image to RGB565 format for proper display
        
        // For now, draw a simple cruise icon using shapes
        tft.setTextColor(color, TFT_BLACK);
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setCursor(iconX, 470);
        if (cruise_speed > 0) {
            tft.print("GRA");
        } else {
            tft.print("GRA");
        }
        
        // Draw speed value
        tft.setTextColor(cruise_speed > 0 ? TFT_WHITE : TFT_DARKGREY, TFT_BLACK);
        tft.setCursor(iconX + 50, 470);
        
        if (cruise_speed > 0) {
            tft.printf("%.0f", cruise_speed);
        } else {
            tft.print("---");
        }
        
        last_cruise_speed = cruise_speed;
    }
}

void DisplayManager::drawTripOdometer(VehicleData &data) {
    // Bottom right: Trip odometer
    if (abs(data.trip_distance - last_trip_distance) > 0.05) {
        tft.fillRect(180, 445, 130, 25, TFT_BLACK);
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextDatum(TR_DATUM);  // Top-right alignment
        
        char tripStr[20];
        sprintf(tripStr, "%.1f km", data.trip_distance);
        tft.drawString(tripStr, 300, 450);  // Right-aligned, moved up more
        tft.setTextDatum(TL_DATUM);  // Reset to top-left
        
        last_trip_distance = data.trip_distance;
    }
}

void DisplayManager::cycleCenterDataUp() {
    centerDataMode = (centerDataMode + 1) % NUM_CENTER_MODES;
    last_center_mode = -1;  // Force mode change detection
    
    Serial.printf("Center data mode: %d\n", centerDataMode);
}

void DisplayManager::cycleCenterDataDown() {
    centerDataMode = (centerDataMode - 1 + NUM_CENTER_MODES) % NUM_CENTER_MODES;
    last_center_mode = -1;  // Force mode change detection
    
    Serial.printf("Center data mode: %d\n", centerDataMode);
}

// Menu control functions

void DisplayManager::toggleMenu() {
    menuActive = !menuActive;
    
    if (menuActive) {
        menuSelection = 0;
        adjustingValue = false;
        clearScreen();
        menuNeedsRedraw = true;
        lastMenuSelection = -1;
        Serial.println("Menu opened");
    } else {
        adjustingValue = false;
        clearScreen();
        drawStaticElements();
        last_center_mode = -1;    // Force redraw
        last_hours = -1;          // Force redraw
        last_cruise_speed = -999; // Force redraw
        last_trip_distance = -999;// Force redraw
        last_outside_temp = -999; // Force redraw
        Serial.println("Menu closed");
    }
}

void DisplayManager::menuUp() {
    if (!menuActive) return;
    
    if (adjustingValue) {
        // Adjusting a value
        if (menuSelection == 0) {
            // Brightness: increase by 10%
            int newBrightness = getBrightness() + 10;
            if (newBrightness > 100) newBrightness = 100;
            setBrightness(newBrightness);
            menuNeedsRedraw = true;
        } else if (menuSelection == 1) {
            // Time setting
            if (adjustingTimeField == 0) {
                // Hours
                tempHours = (tempHours + 1) % 24;
                menuNeedsRedraw = true;
            } else {
                // Minutes
                tempMinutes = (tempMinutes + 1) % 60;
                menuNeedsRedraw = true;
            }
        }
    } else {
        // Navigate menu
        menuSelection = (menuSelection - 1 + NUM_MENU_ITEMS) % NUM_MENU_ITEMS;
        menuNeedsRedraw = true;
        Serial.printf("Menu selection: %d\n", menuSelection);
    }
}

void DisplayManager::menuDown() {
    if (!menuActive) return;
    
    if (adjustingValue) {
        // Adjusting a value
        if (menuSelection == 0) {
            // Brightness: decrease by 10%
            int newBrightness = getBrightness() - 10;
            if (newBrightness < 10) newBrightness = 10;
            setBrightness(newBrightness);
            menuNeedsRedraw = true;
        } else if (menuSelection == 1) {
            // Time setting
            if (adjustingTimeField == 0) {
                // Hours
                tempHours = (tempHours - 1 + 24) % 24;
                menuNeedsRedraw = true;
            } else {
                // Minutes
                tempMinutes = (tempMinutes - 1 + 60) % 60;
                menuNeedsRedraw = true;
            }
        }
    } else {
        // Navigate menu
        menuSelection = (menuSelection + 1) % NUM_MENU_ITEMS;
        menuNeedsRedraw = true;
        Serial.printf("Menu selection: %d\n", menuSelection);
    }
}

void DisplayManager::menuConfirm() {
    if (!menuActive) return;
    
    if (adjustingValue) {
        // Finish adjusting
        if (menuSelection == 1) {
            // Time setting - switch between hours and minutes, or confirm
            if (adjustingTimeField == 0) {
                adjustingTimeField = 1;  // Move to minutes
                menuNeedsRedraw = true;
                Serial.println("Now adjusting minutes");
            } else {
                // Confirm and set time
                setTime(tempHours, tempMinutes);
                adjustingValue = false;
                adjustingTimeField = 0;
                menuNeedsRedraw = true;
                Serial.printf("Time set to %02d:%02d\n", tempHours, tempMinutes);
            }
        } else {
            // Brightness - just exit adjustment mode
            adjustingValue = false;
            menuNeedsRedraw = true;
            Serial.println("Brightness confirmed");
        }
    } else {
        // Start adjusting selected item
        adjustingValue = true;
        menuNeedsRedraw = true;
        
        if (menuSelection == 1) {
            // Initialize time setting with current time
            unsigned long seconds = (millis() + timeSetMillis) / 1000;
            tempHours = (seconds / 3600) % 24;
            tempMinutes = (seconds / 60) % 60;
            adjustingTimeField = 0;  // Start with hours
            Serial.println("Started adjusting time (hours)");
        } else {
            Serial.println("Started adjusting brightness");
        }
    }
}

void DisplayManager::clearScreen() {
    tft.fillScreen(TFT_BLACK);
}

void DisplayManager::drawMenu() {
    // Check if we need to redraw
    int currentBrightness = getBrightness();
    bool selectionChanged = (menuSelection != lastMenuSelection);
    bool adjustingChanged = (adjustingValue != lastAdjustingValue);
    bool timeFieldChanged = (adjustingTimeField != lastAdjustingTimeField);
    bool hoursChanged = (tempHours != lastTempHours);
    bool minutesChanged = (tempMinutes != lastTempMinutes);
    bool brightnessChanged = (currentBrightness != lastBrightnessMenu);
    
    bool anyChange = selectionChanged || adjustingChanged || timeFieldChanged || 
                     hoursChanged || minutesChanged || brightnessChanged || menuNeedsRedraw;
    
    if (!anyChange) {
        return;  // Nothing changed, don't redraw
    }
    
    // Only clear and redraw title/divider on first draw
    if (menuNeedsRedraw) {
        tft.fillScreen(TFT_BLACK);
        
        // Menu title
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextDatum(TC_DATUM);
        tft.drawString("Einstellungen", 160, 30);
        
        // Divider
        tft.drawFastHLine(10, 60, 300, TFT_DARKGREY);
        
        // Draw both items completely on first draw
        selectionChanged = true;
        brightnessChanged = true;
    }
    
    int yPos = 105;  // Starting Y position (moved up slightly)
    
    // ===== Item 0: Brightness =====
    bool item0NeedsUpdate = selectionChanged || brightnessChanged || menuNeedsRedraw ||
                            (adjustingChanged && menuSelection == 0);
    
    if (item0NeedsUpdate) {
        // Clear only if selection changed or first draw
        if (selectionChanged || menuNeedsRedraw) {
            tft.fillRect(15, yPos - 20, 290, 50, TFT_BLACK);
            
            // Draw selection box if this item is selected
            if (menuSelection == 0 && !adjustingValue) {
                tft.drawRect(15, yPos - 20, 290, 50, TFT_WHITE);
                tft.drawRect(16, yPos - 19, 288, 48, TFT_WHITE);
            }
            
            // Draw label (only when redrawing item)
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(TFT_WHITE, TFT_BLACK);
            tft.setTextDatum(TL_DATUM);
            tft.drawString("Helligkeit", 30, yPos);
        }
        
        // Update brightness value (clear only the value area)
        if (brightnessChanged || (adjustingChanged && menuSelection == 0) || menuNeedsRedraw || selectionChanged) {
            tft.fillRect(220, yPos - 5, 65, 30, TFT_BLACK);  // Clear just the value area
            
            char brightStr[20];
            sprintf(brightStr, "%d%%", currentBrightness);
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextDatum(TR_DATUM);
            if (adjustingValue && menuSelection == 0) {
                tft.setTextColor(TFT_GREEN, TFT_BLACK);
            } else {
                tft.setTextColor(TFT_WHITE, TFT_BLACK);
            }
            tft.drawString(brightStr, 285, yPos);
        }
    }
    
    yPos += 70;
    
    // ===== Item 1: Time =====
    bool item1NeedsUpdate = selectionChanged || hoursChanged || minutesChanged || menuNeedsRedraw ||
                            (adjustingChanged && menuSelection == 1) ||
                            (timeFieldChanged && menuSelection == 1);
    
    if (item1NeedsUpdate) {
        // Clear only if selection changed or first draw
        if (selectionChanged || menuNeedsRedraw) {
            tft.fillRect(15, yPos - 20, 290, 50, TFT_BLACK);
            
            // Draw selection box if this item is selected
            if (menuSelection == 1 && !adjustingValue) {
                tft.drawRect(15, yPos - 20, 290, 50, TFT_WHITE);
                tft.drawRect(16, yPos - 19, 288, 48, TFT_WHITE);
            }
            
            // Draw label (only when redrawing item)
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(TFT_WHITE, TFT_BLACK);
            tft.setTextDatum(TL_DATUM);
            tft.drawString("Uhrzeit", 30, yPos);
        }
        
        // Update time value (clear only the value area)
        if (hoursChanged || minutesChanged || (adjustingChanged && menuSelection == 1) || 
            (timeFieldChanged && menuSelection == 1) || menuNeedsRedraw || selectionChanged) {
            tft.fillRect(200, yPos - 5, 85, 35, TFT_BLACK);  // Clear value and underline area
            
            char timeStr[20];
            if (adjustingValue && menuSelection == 1) {
                sprintf(timeStr, "%02d:%02d", tempHours, tempMinutes);
                tft.setFreeFont(&FreeSans12pt7b);
                tft.setTextDatum(TR_DATUM);
                tft.setTextColor(TFT_GREEN, TFT_BLACK);
                tft.drawString(timeStr, 285, yPos);
                
                // Underline the field being adjusted
                int underlineX = (adjustingTimeField == 0) ? 240 : 262;
                tft.drawFastHLine(underlineX, yPos + 22, 20, TFT_GREEN);
            } else {
                unsigned long seconds = (millis() + timeSetMillis) / 1000;
                int hours = (seconds / 3600) % 24;
                int minutes = (seconds / 60) % 60;
                sprintf(timeStr, "%02d:%02d", hours, minutes);
                tft.setFreeFont(&FreeSans12pt7b);
                tft.setTextDatum(TR_DATUM);
                tft.setTextColor(TFT_WHITE, TFT_BLACK);
                tft.drawString(timeStr, 285, yPos);
            }
        }
    }
    
    // Reset text formatting
    tft.setTextDatum(TL_DATUM);
    
    // Update state tracking
    lastMenuSelection = menuSelection;
    lastAdjustingValue = adjustingValue;
    lastAdjustingTimeField = adjustingTimeField;
    lastTempHours = tempHours;
    lastTempMinutes = tempMinutes;
    lastBrightnessMenu = currentBrightness;
    menuNeedsRedraw = false;
}

void DisplayManager::setTime(int hours, int minutes) {
    // Calculate the offset needed
    unsigned long currentSeconds = millis() / 1000;
    unsigned long desiredSeconds = (hours * 3600) + (minutes * 60);
    
    // Set the offset so that millis() + timeSetMillis gives us the desired time
    timeSetMillis = (desiredSeconds * 1000) - millis();
    
    // Force time redraw
    last_hours = -1;
    last_minutes = -1;
}