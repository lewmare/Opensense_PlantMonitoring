#include "radio.h"

#include <RF24.h>

#include "app_state.h"
#include "config.h"
#include "driver/gpio.h"
#include "esp_sleep.h"

namespace {
RF24 radio(config::kCePin, config::kCsPin);
}

void sendWaterplantStatus()
{
  constexpr char kStatus[] = "WATERPLANT_ACTIVE";
  uint8_t payload[sizeof(kStatus)];

  for (size_t i = 0; i < sizeof(kStatus); ++i)
  {
    payload[i] = static_cast<uint8_t>(kStatus[i]) ^ config::kXorKey;
  }

  radio.stopListening();
  radio.openWritingPipe(config::kRadioAddress);
  const bool sent = radio.write(payload, sizeof(payload));
  radio.startListening();

  Serial.println(sent ? "Status sent: WATERPLANT_ACTIVE"
                      : "Failed to send waterplant status");
}

bool processRadioData()
{
  bool txOk = false;
  bool txFailed = false;
  bool rxReady = false;
  radio.whatHappened(txOk, txFailed, rxReady);

  bool commandReceived = false;
  while (radio.available())
  {
    const uint8_t length = radio.getDynamicPayloadSize();
    if (length < 1 || length > 32)
    {
      radio.flush_rx();
      break;
    }

    char message[33] = {0};
    radio.read(message, length);

    for (uint8_t i = 0; i < length; ++i)
    {
      message[i] ^= config::kXorKey;
    }

    Serial.printf("Received: %s\n", message);
    if (strlen(config::kRadioCommand) == 0 ||
        strcmp(message, config::kRadioCommand) == 0)
    {
      commandReceived = true;
    }
  }

  return commandReceived;
}

void setupRadio()
{
  appState.radioReady = radio.begin();
  if (!appState.radioReady)
  {
    Serial.println("nRF24L01 not detected! Continuing without radio.");
    return;
  }

  radio.setChannel(config::kRadioChannel);
  radio.setDataRate(RF24_1MBPS);
  radio.setPALevel(RF24_PA_LOW);
  radio.enableDynamicPayloads();
  radio.maskIRQ(true, true, false);
  radio.openReadingPipe(1, config::kRadioAddress);
  radio.startListening();

  gpio_wakeup_enable(config::kIrqPin, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
}
