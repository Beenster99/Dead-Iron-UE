// The running area's observers for the fault-finding charts (Docs/Diagnosis.md). Owned by that area's thread:
// add one T.Add("check-id", &Observer) per check your chart file defines.
#include "Diagnosis/Observe.h"

namespace DeadIronDiagnosis
{
void AddRunningObservers(ObserverTable& T) { (void)T; }
} // namespace DeadIronDiagnosis
