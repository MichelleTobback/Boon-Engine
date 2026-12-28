#include <Core/Application.h>
#include <cstdlib>
#include <string_view>
#include <algorithm>

#include "Core/RuntimeState.h"
#include "Project/ProjectLoader.h"

using namespace Runtime;

static Boon::ProjectConfig ProjectConfigFromArgs(int argc, char** argv)
{
	std::filesystem::path path = argc > 1
		? argv[1]
		: "../../..\\Sandbox\\Sandbox.bproj";

	return Boon::ProjectLoader::LoadFromFile(path).Value;
}

int main(int argc, char** argv)
{
	Boon::ProjectConfig config = ProjectConfigFromArgs(argc, argv);

	// A local editor launch overrides only this process's project settings.
	// The project still starts networking when its scene is ready.
	if (const char* role = std::getenv("BOON_NET_ROLE"))
	{
		auto& settings = config.Runtime.Network;
		const std::string_view mode(role);
		if (mode == "server" || mode == "client")
		{
			settings.NetMode = mode == "server" ? Boon::ENetDriverMode::DedicatedServer : Boon::ENetDriverMode::Client;
			settings.Ip = "127.0.0.1";
			settings.LoopbackOnly = true;
			if (const char* port = std::getenv("BOON_NET_PORT"))
				settings.Port = uint16_t(std::clamp(std::atoi(port), 1, 65535));
			if (const char* clients = std::getenv("BOON_NET_CLIENTS"))
				settings.MaxClients = std::clamp(std::atoi(clients), 2, 4);
		}
	}

	Boon::Application app{ config.Runtime };
	app.Run(std::make_shared<RuntimeState>());

	return 0;
}