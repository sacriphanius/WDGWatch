import serial
import sys
import time

try:
    ser = serial.Serial('/dev/ttyACM0', 115200, timeout=1)
    # Toggling DTR/RTS can sometimes trigger or prevent reset on ESP32-S3 CDC
    ser.setDTR(True)
    ser.setRTS(True)
    print("Listening to /dev/ttyACM0 at 115200... Press Ctrl+C to stop.")
    while True:
        line = ser.readline()
        if line:
            print(line.decode('utf-8', errors='ignore').strip())
except Exception as e:
    print(f"Error: {e}")
