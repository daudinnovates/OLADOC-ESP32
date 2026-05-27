// ESP32 side of the hardware key.
// The C++ app sends SEND_KEY on COM5 and expects this exact reply.
const char *EXPECTED_REQUEST = "SEND_KEY";
const char *SECURITY_KEY = "OLADOC_KEY_123";

// Stores one serial line until Enter/newline is received.
String inputLine;

void setup()
{
  // Must match CBR_115200 in main.cpp.
  Serial.begin(115200);
  inputLine.reserve(32);
}

void loop()
{
  while (Serial.available() > 0)
  {
    char ch = (char)Serial.read();

    if (ch == '\n' || ch == '\r')
    {
      inputLine.trim();

      // Only answer when the PC app sends the correct request.
      if (inputLine == EXPECTED_REQUEST)
      {
        Serial.println(SECURITY_KEY);
      }
      inputLine = "";
    }
    else
    {
      inputLine += ch;

      // Drop oversized input so random serial data cannot grow the String forever.
      if (inputLine.length() > 64)
      {
        inputLine = "";
      }
    }
  }
}
