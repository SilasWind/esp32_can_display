#include "display_manager.h"

DisplayManager::DisplayManager() : tft(TFT_eSPI()) {
    currentScreen = 0;
    brightness = 255;  // Default to 100%
    last_speed = -999;
    last_rpm = -999;
    last_instant_cons = -999;
    last_avg_cons = -999;
    last_coolant_temp = -999;
    last_trip_distance = -999;
}

void DisplayManager::begin() {
    // Initialize backlight PWM
    ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RESOLUTION);
    ledcAttachPin(TFT_LED_PIN, PWM_CHANNEL);
    ledcWrite(PWM_CHANNEL, brightness);  // Turn on at 100%
    
    Serial.println("✓ Backlight initialized");
    
    // Initialize display
    tft.init();
    tft.setRotation(1);  // Landscape mode
    tft.fillScreen(TFT_BLACK);
    
    // Welcome screen
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(3);
    tft.setCursor(120, 140);
    tft.print("Golf V Display");
    tft.setTextSize(2);
    tft.setCursor(150, 180);
    tft.print("Initializing...");
    
    delay(2000);
    
    // Draw initial screen
    tft.fillScreen(TFT_BLACK);
    drawStaticElements();
    
    Serial.println("✓ Display initialized");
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
    switch(currentScreen) {
        case 0:
            drawScreen0(data);  // Main screen
            break;
        case 1:
            drawScreen1(data);  // Trip computer
            break;
        case 2:
            drawScreen2(data);  // Diagnostics
            break;
    }
}

void DisplayManager::drawStaticElements() {
    // Draw based on current screen
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.setTextSize(2);
    
    switch(currentScreen) {
        case 0:  // Main screen labels
            tft.setCursor(10, 10);
            tft.print("SPEED");
            
            tft.setCursor(300, 10);
            tft.print("RPM");
            
            tft.setCursor(10, 170);
            tft.print("INSTANT");
            
            tft.setCursor(280, 170);
            tft.print("COOLANT");
            break;
            
        case 1:  // Trip computer labels
            tft.setCursor(150, 10);
            tft.print("TRIP COMPUTER");
            
            tft.setCursor(10, 60);
            tft.print("Distance:");
            
            tft.setCursor(10, 120);
            tft.print("Average:");
            
            tft.setCursor(10, 180);
            tft.print("Fuel Used:");
            break;
            
        case 2:  // Diagnostics labels
            tft.setCursor(160, 10);
            tft.print("DIAGNOSTICS");
            
            tft.setCursor(10, 60);
            tft.print("Speed:");
            
            tft.setCursor(10, 100);
            tft.print("RPM:");
            
            tft.setCursor(10, 140);
            tft.print("Temp:");
            
            tft.setCursor(10, 180);
            tft.print("Fuel µl:");
            break;
    }
}

void DisplayManager::drawScreen0(VehicleData &data) {
    // Main screen: Speed, RPM, Instant consumption, Coolant temp
    
    // Speed (large, center-left)
    if (data.speed != last_speed) {
        tft.setTextSize(6);
        tft.setTextColor(TFT_CYAN, TFT_BLACK);
        tft.setCursor(10, 50);
        tft.printf("%3.0f", data.speed);
        
        tft.setTextSize(2);
        tft.setCursor(10, 130);
        tft.print("km/h");
        
        last_speed = data.speed;
    }
    
    // RPM (large, center-right)
    if (data.rpm != last_rpm) {
        tft.setTextSize(5);
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setCursor(280, 60);
        tft.printf("%4.0f", data.rpm);
        
        last_rpm = data.rpm;
    }
    
    // Instant consumption (bottom-left)
    if (data.instant_consumption != last_instant_cons) {
        tft.setTextSize(3);
        
        if (data.instant_consumption < 0) {
            // Idling - show L/h
            tft.setTextColor(TFT_ORANGE, TFT_BLACK);
            tft.setCursor(10, 210);
            tft.printf("%4.1f L/h", -data.instant_consumption);
        } else {
            tft.setTextColor(TFT_YELLOW, TFT_BLACK);
            tft.setCursor(10, 210);
            tft.printf("%4.1f    ", data.instant_consumption);
            
            tft.setTextSize(2);
            tft.setCursor(10, 250);
            tft.print("l/100km");
        }
        
        last_instant_cons = data.instant_consumption;
    }
    
    // Coolant temp (bottom-right)
    if (data.coolant_temp != last_coolant_temp) {
        tft.setTextSize(4);
        
        // Color based on temperature
        uint16_t color = TFT_GREEN;
        if (data.coolant_temp > 100) color = TFT_RED;
        else if (data.coolant_temp > 95) color = TFT_ORANGE;
        else if (data.coolant_temp < 60) color = TFT_BLUE;
        
        tft.setTextColor(color, TFT_BLACK);
        tft.setCursor(280, 220);
        tft.printf("%3.0f", data.coolant_temp);
        
        tft.setTextSize(2);
        tft.setCursor(380, 250);
        tft.print("C");
        
        last_coolant_temp = data.coolant_temp;
    }
    
    // Data validity indicator
    if (!data.data_valid) {
        tft.setTextSize(2);
        tft.setTextColor(TFT_RED, TFT_BLACK);
        tft.setCursor(200, 300);
        tft.print("NO CAN DATA");
    } else {
        tft.fillRect(200, 300, 150, 20, TFT_BLACK);  // Clear warning
    }
}

void DisplayManager::drawScreen1(VehicleData &data) {
    // Trip computer screen
    
    // Distance
    if (data.trip_distance != last_trip_distance) {
        tft.setTextSize(4);
        tft.setTextColor(TFT_CYAN, TFT_BLACK);
        tft.setCursor(200, 60);
        tft.printf("%6.2f km", data.trip_distance);
        last_trip_distance = data.trip_distance;
    }
    
    // Average consumption
    if (data.average_consumption != last_avg_cons) {
        tft.setTextSize(4);
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.setCursor(200, 120);
        tft.printf("%5.1f    ", data.average_consumption);
        
        tft.setTextSize(2);
        tft.setCursor(200, 150);
        tft.print("l/100km");
        
        last_avg_cons = data.average_consumption;
    }
    
    // Fuel used
    float fuel_used = data.total_fuel_ul / 1000000.0;
    tft.setTextSize(4);
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.setCursor(200, 180);
    tft.printf("%6.3f L", fuel_used);
    
    // Instructions
    tft.setTextSize(1);
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.setCursor(10, 300);
    tft.print("Hold button to reset trip");
}

void DisplayManager::drawScreen2(VehicleData &data) {
    // Diagnostics screen - all raw values
    
    tft.setTextSize(3);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    
    tft.setCursor(200, 60);
    tft.printf("%6.2f km/h", data.speed);
    
    tft.setCursor(200, 100);
    tft.printf("%7.1f rpm", data.rpm);
    
    tft.setCursor(200, 140);
    tft.printf("%5.1f C  ", data.coolant_temp);
    
    tft.setCursor(200, 180);
    tft.printf("%lu", data.total_fuel_ul);
    
    tft.setTextSize(2);
    tft.setCursor(10, 240);
    tft.printf("Instant: %5.1f l/100km", data.instant_consumption);
    
    // Show current brightness
    tft.setCursor(10, 280);
    tft.printf("Brightness: %d%%", getBrightness());
}

void DisplayManager::nextScreen() {
    currentScreen = (currentScreen + 1) % NUM_SCREENS;
    tft.fillScreen(TFT_BLACK);
    drawStaticElements();
    
    // Reset last values to force redraw
    last_speed = -999;
    last_rpm = -999;
    last_instant_cons = -999;
    last_avg_cons = -999;
    last_coolant_temp = -999;
    last_trip_distance = -999;
}

void DisplayManager::previousScreen() {
    currentScreen = (currentScreen - 1 + NUM_SCREENS) % NUM_SCREENS;
    tft.fillScreen(TFT_BLACK);
    drawStaticElements();
    
    // Reset last values to force redraw
    last_speed = -999;
    last_rpm = -999;
    last_instant_cons = -999;
    last_avg_cons = -999;
    last_coolant_temp = -999;
    last_trip_distance = -999;
}