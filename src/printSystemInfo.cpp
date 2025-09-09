  #include <Arduino.h>
  #include <esp_chip_info.h>
  /**
   * Prints system info to the serial monitor as shown below:
   * 
   *  --- System Info ---
   *  model          ESP32
   *  cores          2
   *  features       WIFI b/g/n   BLE   BT
   *  revision       3
   *  full_revision  301
  */
  void printSystemInfo()
  {
    const char *chipModel[] = {"UNKOWN", "ESP32", "ESP32-S", "", "", "ESP32-C3", "ESP32-H2", "", "", "ESP32-S3"};
    const char *chipFeatures[] = {"FLASH", "WIFI b/g/n", "", "", "BLE", "BT", "IEEE 802.15.4", "PSRAM"};
    esp_chip_info_t chipInfo;
    esp_chip_info(&chipInfo);
    uint32_t b = 1;
    
    Serial.println("\nSystem Info\n-----------");
    Serial.printf("model          %d=%s\ncores          %d\n", chipInfo.model, chipModel[chipInfo.model], chipInfo.cores);
    Serial.print("features       ");
    for (int i = 0; i < 8; i++)
    { // output the bit-coded features
      if (chipInfo.features & b) Serial.printf("%s   ", chipFeatures[i]);
      b <<= 1; // mask the next bit
    }
    Serial.printf("\nrevision       %d\n\n", chipInfo.revision);

    Serial.printf("Flash  size: %d\n", ESP.getFlashChipSize());
    Serial.printf("Stack  size: %d\n", uxTaskGetStackHighWaterMark(NULL));
    Serial.printf("Total  heap: %d\n", ESP.getHeapSize());
    Serial.printf("Free   heap: %d\n", ESP.getFreeHeap());
    if (psramFound())
    {
      Serial.printf("Total PSRAM: %d\n", ESP.getPsramSize());
      Serial.printf("Free  PSRAM: %d\n", ESP.getFreePsram());
    }
    else
    {
      Serial.printf("No PSRAM found");
    }

    Serial.printf("ESP-IDF Version: %s\n", ESP.getSdkVersion());
    Serial.printf("Arduino Core Version: %d.%d.%d\n\n",
                  ESP_ARDUINO_VERSION_MAJOR,
                  ESP_ARDUINO_VERSION_MINOR,
                  ESP_ARDUINO_VERSION_PATCH);
  }