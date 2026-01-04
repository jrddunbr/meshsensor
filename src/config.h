#pragma once

// Meshcore protocol config.
#define MC_PROTOCOL_VERSION 0x01
#define MC_NODE_ID 0x0001
#define MC_BROADCAST_ID 0xFFFF

// Meshcore advert/discovery config.
#define MC_ENABLE_ADVERTS 0
#define MC_ADVERT_INTERVAL_MS 30000
#define MC_DISCOVER_INTERVAL_MS 30000

// LoRa radio config.
#define LORA_FREQUENCY 910.525E6
#define LORA_SYNC_WORD 0x12
#define LORA_TX_POWER 20
#define LORA_SPREADING_FACTOR 7
#define LORA_SIGNAL_BANDWIDTH 62.5E3
#define LORA_CODING_RATE 5

// Feather RP2040 RFM pin defaults. Adjust if you are wiring differently.
#define LORA_CS 16
#define LORA_RST 17
#define LORA_IRQ 21

// SPI pins used by the built-in RFM95 on Feather RP2040 RFM.
#define LORA_SCK 14
#define LORA_MISO 8
#define LORA_MOSI 15
