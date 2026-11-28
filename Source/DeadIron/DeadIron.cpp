#include "DeadIron.h"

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
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FDeadIronModule, DeadIron, "DeadIron");
