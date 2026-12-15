#include "DeadIron.h"

#include "MetasoundFrontendModuleRegistrationMacros.h"
#include "Modules/ModuleManager.h"
#include "Net/DINetVersion.h"

DEFINE_LOG_CATEGORY(LogDeadIron);

class FDeadIronModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		// Only the same build joins the same game (Net/DINetVersion.h), set before any connection.
		DINetVersion::Install();
		// Our MetaSound nodes (Fix/DIGranularNode).
		METASOUND_REGISTER_ITEMS_IN_MODULE
	}

	virtual void ShutdownModule() override
	{
		METASOUND_UNREGISTER_ITEMS_IN_MODULE
	}
};

METASOUND_IMPLEMENT_MODULE_REGISTRATION_LIST
IMPLEMENT_PRIMARY_GAME_MODULE(FDeadIronModule, DeadIron, "DeadIron");
