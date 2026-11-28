#include "Condition/Filler.h"

#include <algorithm>

#include "Condition/Condition.h"
#include "Condition/RustField.h"
#include "Workshop/Finish.h"

namespace DeadIronCondition
{
const FillerTuning& FillerTune()
{
	static const FillerTuning T;
	return T;
}

bool HasHoles(const std::string& Part, const DeadIronWorkshop::PartFinish& F)
{
	return Holey(Part, "paint") && HoleCut(F.Holes) > 0;
}

EFillStage FillStage(const DeadIronWorkshop::PartFinish& F)
{
	if (F.Filled < 1) return EFillStage::Fill;
	if (F.Sanded < 1) return EFillStage::Sand;
	return EFillStage::Done;
}

std::string FillCheck(const std::string& Part, const DeadIronWorkshop::PartFinish& F)
{
	if (!HasHoles(Part, F)) return "No holes in it to fill.";
	if (FillStage(F) == EFillStage::Done)
		return F.Repainted() ? "Its holes are filled and painted over." : "Filled and sanded smooth. Prime it with the rest of the panel.";
	if (F.Filled <= 0 && (!F.bBlasted || F.Rust > 0.05))
		return "Blast it back to bare metal first: filler won't stick to rust or old paint.";
	return std::string();
}

double StepFiller(DeadIronWorkshop::PartFinish& F, double Dt, const FillerTuning& T)
{
	const double H = std::max(0.0, std::min(1.0, F.Holes));
	if (F.Filled < 1)
	{
		F.Filled = std::min(1.0, F.Filled + Dt / (T.FillBase + T.FillPerHoles * H));
		return F.Filled;
	}
	F.Sanded = std::min(1.0, F.Sanded + Dt / (T.SandBase + T.SandPerHoles * H));
	return F.Sanded;
}

const char* FillerBeforePrimer(const DeadIronWorkshop::PartFinish& F)
{
	if (F.Filled > 0 && F.Filled < 1) return "Finish filling its holes first.";
	if (F.Filled >= 1 && F.Sanded < 1) return "Sand the filler smooth first.";
	return nullptr;
}

double OpenCut(double Cut, double Filled, const FillerTuning& T)
{
	if (Cut <= 0) return -1;
	if (Filled >= 1) return -1;
	return Cut - std::max(0.0, Filled) * T.CloseBy;
}
} // namespace DeadIronCondition
