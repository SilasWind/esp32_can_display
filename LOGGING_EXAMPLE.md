# CAN Message Logging

This project supports logging all received CAN messages to your computer in candump format via Serial output.

## Log Format

Messages are logged in the standard candump format:
```
(0000003639.017900) can0 550#000000
(0000003639.018100) can0 280#411F2C0D1F001F1A
(0000003639.018100) can0 320#24002D0100020080
(0000003639.018400) can0 480#1400C26C190006A5
```

Format: `(seconds.microseconds) interface CAN_ID#DATA_BYTES`

## Usage

### Enable Logging

To enable CAN logging, call `enableLogging()` after initializing the CAN parser:

```cpp
void setup() {
    // ... other initialization code ...
    
    canParser.begin();
    
    // Enable logging to Serial
    canParser.enableLogging();
}
```

### Disable Logging

To stop logging:

```cpp
canParser.disableLogging();
```

### Check Logging Status

```cpp
if (canParser.isLogging()) {
    Serial.println("Logging is active");
}
```

## Capturing Logs on Your Computer

### Using PlatformIO

```bash
# Redirect serial monitor output to a file
pio device monitor > canlog.txt

# Or with filtering (to exclude other Serial.print messages)
pio device monitor | grep "^(" > canlog.txt
```

### Using screen

```bash
screen -L -Logfile canlog.txt /dev/ttyUSB0 115200
```

### Using cat (Linux)

```bash
cat /dev/ttyUSB0 > canlog.txt
```

## Example: Log for 60 seconds then stop

```cpp
unsigned long logStartTime = 0;
bool loggingStarted = false;

void setup() {
    canParser.begin();
    canParser.enableLogging();
}

void loop() {
    canParser.update();
    
    if (!loggingStarted && canParser.isLogging()) {
        logStartTime = millis();
        loggingStarted = true;
    }
    
    if (loggingStarted && millis() - logStartTime > 60000) {
        canParser.disableLogging();
        Serial.println("Stopped logging after 60 seconds");
        loggingStarted = false;
    }
}
```

## Tips

- Make sure to disable other Serial output in your code if you want clean candump-only logs
- The logs will be mixed with any other `Serial.print()` calls - use grep to filter them
- Use high baud rate (115200 or higher) to avoid losing messages on busy CAN buses
- You can import the log file into tools like Wireshark or cantools for analysis
