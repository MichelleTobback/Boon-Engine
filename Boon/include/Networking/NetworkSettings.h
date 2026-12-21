#pragma once
#include "NetAuthority.h"
#include <string>

namespace Boon
{
	struct NetworkSettings
	{
		ENetDriverMode NetMode = ENetDriverMode::Standalone;

		std::string Ip = "127.0.0.1"; // default local host
		uint16_t Port = 27020u;
		uint32_t MaxClients = 0; // zero keeps the existing unlimited policy
		bool LoopbackOnly = false;
	};
}
