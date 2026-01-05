#pragma once

// Meshcore identity config.
#define MC_NODE_ID 0x0001 // Adjust if your node id's collide for some reason

// Meshcore advert/discovery config.
#define MC_NODE_NAME "Meshcore Sensor" // Name of the node
#define MC_ENABLE_ADVERTS 0 // Enable advertisement packets
#define MC_ADVERT_INTERVAL_MS (30 * 60 * 1000) // Advert every 30 minutes.
#define MC_DEBUG 1
#define MC_PRINT_KEYS 1 // Print the ed25519 keys for debugging

// LoRa radio config. This is using the US Defaults; adjust for your locality.
#define MC_LORA_FREQUENCY 910525000L // Hz
#define MC_LORA_TX_POWER 20 // dBm output power
#define MC_LORA_SPREADING_FACTOR 7 // Between 5 and 12, 7 through 12 most common
#define MC_LORA_SIGNAL_BANDWIDTH 62500L // Hz
#define MC_LORA_CODING_RATE 5 // Between 5 and 8, increases error correction bits

// Feather RP2040 RFM pin defaults. Adjust if you are wiring differently.
#define MC_LORA_CS 16
#define MC_LORA_RST 17
#define MC_LORA_IRQ 21

// SPI pins used by the built-in RFM95 on Feather RP2040 RFM.
#define MC_LORA_SCK 14
#define MC_LORA_MISO 8
#define MC_LORA_MOSI 15
