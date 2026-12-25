// AViShaTelegram - Example 07: Background polling with FreeRTOS
// Telegram polling runs in its own task. The Arduino loop() remains available.
// This version includes DNS, heap, and task-stack diagnostics for troubleshooting.
//
// IMPORTANT:
// - Do not call bot methods from loop() while the Telegram task is running.
//   Keep all bot operations inside telegramTask()/handleTelegramMessage().
// - This is background polling, not non-blocking HTTP. getUpdates() still
//   waits inside its own task, without blocking the main loop.
// - setInsecureTLS(true) is for testing only. Use setCACert() in production.

#include <WiFi.h>
#include <AViShaTelegram.h>
#include <esp_heap_caps.h>

const char *WIFI_SSID = "NAMA_WIFI";
const char *WIFI_PASS = "PASSWORD_WIFI";
const char *BOT_TOKEN = "TOKEN_BOTFATHER";
const char *ALLOWED_CHAT_ID = "123456789"; // Replace with your Chat ID.

AViShaTelegram bot;

const uint32_t TELEGRAM_POLL_INTERVAL_MS = 1000;
const uint32_t TELEGRAM_ERROR_INTERVAL_MS = 5000;

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }

  Serial.println();
  Serial.print("WiFi connected. IP: ");
  Serial.println(WiFi.localIP());
}

void printDiagnostics() {
  Serial.printf("[TG] Free heap: %u bytes\n",
                static_cast<unsigned>(ESP.getFreeHeap()));

  Serial.printf("[TG] Free internal heap: %u bytes\n",
                static_cast<unsigned>(
                  heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));

  Serial.printf("[TG] Largest internal block: %u bytes\n",
                static_cast<unsigned>(
                  heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));

  // Keep the raw FreeRTOS high-water-mark value to avoid assuming its unit
  // across different ESP32 Arduino/ESP-IDF versions.
  Serial.printf("[TG] Task stack high-water mark: %u\n",
                static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
}

void handleTelegramMessage(const AViShaTelegramMessage &message) {
  Serial.print("[TG] Message: ");
  Serial.println(message.text);

  if (message.command == "start") {
    bot.sendMessageTo(message.chatId,
      "ESP32 Telegram bot aktif.\nKirim /help untuk melihat perintah.");
  }
  else if (message.command == "help") {
    bot.sendMessageTo(message.chatId,
      "/start - Mulai bot\n"
      "/status - Status ESP32\n"
      "/help - Bantuan");
  }
  else if (message.command == "status") {
    String reply = "ESP32 online\n";
    reply += "WiFi RSSI: " + String(WiFi.RSSI()) + " dBm";
    bot.sendMessageTo(message.chatId, reply);
  }
  else {
    bot.sendMessageTo(message.chatId,
      "Perintah tidak dikenal. Kirim /help.");
  }
}

void telegramTask(void *parameter) {
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[TG] WiFi disconnected; waiting for reconnect.");
      vTaskDelay(pdMS_TO_TICKS(TELEGRAM_ERROR_INTERVAL_MS));
      continue;
    }

    Serial.println("\n[TG] --- Before Telegram request ---");

    IPAddress telegramIP;
    const bool dnsOK = WiFi.hostByName("api.telegram.org", telegramIP);

    Serial.printf("[TG] DNS lookup: %s", dnsOK ? "OK" : "FAILED");
    if (dnsOK) {
      Serial.printf(" - %s", telegramIP.toString().c_str());
    }
    Serial.println();

    printDiagnostics();

    if (!dnsOK) {
      Serial.println("[TG] Request skipped because DNS lookup failed.");
      vTaskDelay(pdMS_TO_TICKS(TELEGRAM_ERROR_INTERVAL_MS));
      continue;
    }

    const bool success = bot.getUpdates(0);

    if (success) {
      const uint8_t count = bot.getMessageCount();

      for (uint8_t i = 0; i < count; i++) {
        AViShaTelegramMessage message;
        if (bot.getMessage(i, message)) {
          handleTelegramMessage(message);
        }
      }
    } else {
      Serial.printf("[TG] HTTP code: %d\n", bot.getHTTPCode());
      Serial.print("[TG] Error: ");
      Serial.println(bot.getLastError());
    }

    Serial.println("[TG] --- After Telegram request ---");
    printDiagnostics();

    vTaskDelay(pdMS_TO_TICKS(
      success ? TELEGRAM_POLL_INTERVAL_MS : TELEGRAM_ERROR_INTERVAL_MS
    ));
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  connectWiFi();

  bot.setBotToken(BOT_TOKEN);
  bot.setAllowedChatId(ALLOWED_CHAT_ID);
  bot.setTimeout(15000);
  bot.setUpdateLimit(10);
  bot.setInsecureTLS(true); // Testing only. Use setCACert() in production.

  if (!bot.begin()) {
    Serial.print("[TG] Initialization failed: ");
    Serial.println(bot.getLastError());
    return;
  }

  const BaseType_t taskCreated = xTaskCreate(
    telegramTask,
    "TelegramTask",
    8192,
    nullptr,
    1,
    nullptr
  );

  if (taskCreated != pdPASS) {
    Serial.println("[TG] Failed to create Telegram task.");
  } else {
    Serial.println("[TG] Background polling task started.");
  }
}

void loop() {
  // Main application keeps running while Telegram polling is handled
  // by telegramTask().
  // Example: read a sensor or control an output here.
  // Do not call bot methods here while telegramTask() is active.
  delay(10);
}
