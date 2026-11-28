#include "DeadIron.h"

#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogDeadIron);

class FDeadIronModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		UE_LOG(LogDeadIron, Log, TEXT("Dead Iron module up"));
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FDeadIronModule, DeadIron, "DeadIron");
