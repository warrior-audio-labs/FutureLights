#pragma once
#include <cstdint>

static constexpr uint32_t SL_MSG_MAGIC = 0x534C4654; // "SLFT"
static constexpr uint32_t SL_MSG_VERSION = 1;

struct SessionLightsMsg {
	uint32_t magic = SL_MSG_MAGIC;
	uint32_t version = SL_MSG_VERSION;
	// Future Lights -> SessionLights
	bool clockPresent = false;
	bool clockPulse = false;
	bool running = false;
	int currentBlock = 0; // 0-15
	// SessionLights -> Future Lights
	bool hasBlockRequest = false;
	int requestedBlock = 0; // 0-15
};
