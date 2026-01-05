#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SHT4x.h>

#include "config.h"
#include <meshcore.h>

namespace {

Adafruit_SHT4x sht4 = Adafruit_SHT4x();
meshcore::Node meshcore_node;

void setup_sht4x() {
  if (!sht4.begin()) {
    Serial.println("SHT4x not found");
    while (true) {
      delay(100);
    }
  }
  sht4.setPrecision(SHT4X_HIGH_PRECISION);
  sht4.setHeater(SHT4X_NO_HEATER);
}

void fill_telemetry(void* ctx, meshcore::TelemetryBuilder& builder) {
  (void)ctx;
  sensors_event_t humidity;
  sensors_event_t temp;
  if (!sht4.getEvent(&humidity, &temp)) {
    return;
  }
  builder.addTemperatureC(temp.temperature);
  builder.addHumidity(humidity.relative_humidity);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  while (!Serial) {
    delay(10);
  }

  Serial.println("Waiting 5s for serial attach...");
  delay(5000);

  Wire.begin();
  setup_sht4x();

  meshcore::Config mc_config;
  mc_config.node_id = MC_NODE_ID;
  mc_config.node_name = MC_NODE_NAME;
  mc_config.enable_adverts = MC_ENABLE_ADVERTS;
  mc_config.advert_interval_ms = MC_ADVERT_INTERVAL_MS;
  mc_config.debug = MC_DEBUG;
  mc_config.print_keys = MC_PRINT_KEYS;
  mc_config.log = &Serial;
  mc_config.lora.frequency = MC_LORA_FREQUENCY;
  mc_config.lora.tx_power = MC_LORA_TX_POWER;
  mc_config.lora.spreading_factor = MC_LORA_SPREADING_FACTOR;
  mc_config.lora.signal_bandwidth = MC_LORA_SIGNAL_BANDWIDTH;
  mc_config.lora.coding_rate4 = MC_LORA_CODING_RATE;
  mc_config.lora.cs_pin = MC_LORA_CS;
  mc_config.lora.rst_pin = MC_LORA_RST;
  mc_config.lora.irq_pin = MC_LORA_IRQ;
  mc_config.lora.sck_pin = MC_LORA_SCK;
  mc_config.lora.miso_pin = MC_LORA_MISO;
  mc_config.lora.mosi_pin = MC_LORA_MOSI;

  meshcore::Hooks hooks;
  hooks.ctx = nullptr;
  hooks.fill_telemetry = fill_telemetry;

  if (!meshcore_node.begin(mc_config, hooks)) {
    Serial.println("MeshCore init failed");
    while (true) {
      delay(100);
    }
  }

  Serial.println("Meshcore sensor node ready");
}

void loop() {
  meshcore_node.loop(millis());
  delay(10);
}
