# Oladoc - Doctor Appointment System

The program only runs while an ESP32 security key is connected on `COM5`.

1. Open `esp32_security_key.ino` in the Arduino IDE
2. Select your ESP32 board and upload the sketch
3. Confirm Windows shows the board as `COM5`
4. Run `compile.bat`

| Admin Login| admin | admin |

## Appointment Status Flow

1. Pending– patient books
2. Approved – doctor approves
3. Completed – patient checks in from the patient menu
