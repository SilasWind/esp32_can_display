#include "button_manager.h"

ButtonManager::ButtonManager()
{
    buttons[0] = {BTN_SWITCH_SCREEN, 0, 0, false, false};
    buttons[1] = {BTN_MENU_UP, 0, 0, false, false};
    buttons[2] = {BTN_MENU_DOWN, 0, 0, false, false};
    buttons[3] = {BTN_CONFIRM, 0, 0, false, false};
}

void ButtonManager::begin()
{
    // Set all button pins as INPUT_PULLUP
    // This means they read HIGH normally, LOW when shorted to GND
    pinMode(BTN_SWITCH_SCREEN, INPUT_PULLUP);
    pinMode(BTN_MENU_UP, INPUT_PULLUP);
    pinMode(BTN_MENU_DOWN, INPUT_PULLUP);
    pinMode(BTN_CONFIRM, INPUT_PULLUP);

    Serial.println("✓ Buttons initialized (active LOW)");
    Serial.println("  GPIO 25 = SWITCH SCREEN");
    Serial.println("  GPIO 26 = MENU UP");
    Serial.println("  GPIO 33 = MENU DOWN");
    Serial.println("  GPIO 32 = CONFIRM");
}

void ButtonManager::update()
{
    for (int i = 0; i < 4; i++)
    {
        bool isPressed = (digitalRead(buttons[i].pin) == LOW);

        if (isPressed && !buttons[i].wasPressed)
        {
            // Button just pressed
            buttons[i].pressTime = millis();
            buttons[i].wasPressed = true;
            buttons[i].longPressHandled = false;
        }
        else if (!isPressed && buttons[i].wasPressed)
        {
            // Button just released
            buttons[i].wasPressed = false;
            buttons[i].longPressHandled = false;
        }
    }
}

bool ButtonManager::isSwitchScreenPressed()
{
    unsigned long now = millis();
    if (buttons[0].wasPressed &&
        now - buttons[0].pressTime > DEBOUNCE_MS &&
        now - buttons[0].lastTriggerTime > TRIGGER_COOLDOWN_MS)
    {
        buttons[0].wasPressed = false;
        buttons[0].lastTriggerTime = now;
        return true;
    }
    return false;
}

bool ButtonManager::isMenuUpPressed()
{
    unsigned long now = millis();
    if (buttons[1].wasPressed &&
        now - buttons[1].pressTime > DEBOUNCE_MS &&
        now - buttons[1].lastTriggerTime > TRIGGER_COOLDOWN_MS)
    {
        buttons[1].wasPressed = false;
        buttons[1].lastTriggerTime = now;
        return true;
    }
    return false;
}

bool ButtonManager::isMenuDownPressed()
{
    unsigned long now = millis();
    if (buttons[2].wasPressed &&
        now - buttons[2].pressTime > DEBOUNCE_MS &&
        now - buttons[2].lastTriggerTime > TRIGGER_COOLDOWN_MS)
    {
        buttons[2].wasPressed = false;
        buttons[2].lastTriggerTime = now;
        return true;
    }
    return false;
}

bool ButtonManager::isConfirmPressed()
{
    // Short press only
    unsigned long now = millis();
    if (buttons[3].wasPressed &&
        now - buttons[3].pressTime > DEBOUNCE_MS &&
        now - buttons[3].pressTime < LONG_PRESS_MS &&
        now - buttons[3].lastTriggerTime > TRIGGER_COOLDOWN_MS)
    {
        buttons[3].wasPressed = false;
        buttons[3].lastTriggerTime = now;
        return true;
    }
    return false;
}

bool ButtonManager::isConfirmLongPressed()
{
    // Long press (for future trip reset)
    if (buttons[3].wasPressed &&
        !buttons[3].longPressHandled &&
        millis() - buttons[3].pressTime > LONG_PRESS_MS)
    {
        buttons[3].longPressHandled = true;
        Serial.println("CONFIRM long pressed");
        return true;
    }
    return false;
}
