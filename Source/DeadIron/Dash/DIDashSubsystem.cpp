#include "Dash/DIDashSubsystem.h"
#include "UI/Front/DIStyle.h"

#include "CanvasItem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Dash/DICabPanTest.h"
#include "Dash/DIDashTest.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixTypes.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/Texture2DResource.h"
#include "Sim/Vehicle/Truck.h"
#include "TextureResource.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIDash, Log, All);

namespace DIDashDetail
{
using DeadIronSim::V3;
using namespace DeadIronDash;

FString DashData(const TCHAR* Rel) { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Rel); }
std::string DashStd(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }

const TCHAR* FaceMaterialPath = TEXT("/Game/Dash/M_DIDialFace.M_DIDialFace");
// The needles' cream (Dead Iron's 0xe8e2cc), the lamps' colours lit (oil amber, water and charge red).
const FLinearColor NeedleCream = FLinearColor(FColor(0xe8, 0xe2, 0xcc));
const FColor LampColour[LampCount] = {FColor(0xff, 0xb0, 0x20), FColor(0xff, 0x30, 0x18), FColor(0xff, 0x30, 0x18)};
// How far from the camera a truck's needles are still turned (cm): further off they can't be read.
constexpr double TurnWithin = 4000.0;

// A design point (m, about her centre of mass) in her root's frame (cm).
FVector Local(const ADITruck* T, const V3& P) { return DITruckFrame::ToUnreal(P - T->Sim()->Kit().Com); }
FVector LocalDir(const V3& D) { return DITruckFrame::DirToUnreal(D); }
} // namespace DIDashDetail
using namespace DIDashDetail;

UDIDashSubsystem* UDIDashSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIDashSubsystem>() : nullptr;
}

bool UDIDashSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIDashSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIDashSubsystem, STATGROUP_Tickables); }

void UDIDashSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	std::string Err;
	const bool bTune = DeadIronDash::ReadDashFile(DashStd(DashData(TEXT("Data/Dash/dash.json"))), Tuning, &Err);
	const bool bWorks = DeadIronSim::Json::ParseFile(DashStd(DashData(TEXT("Data/Fix/works.json"))), Works, &Err);
	bLoaded = bWorks;
	if (!bTune)
	{
		UE_LOG(LogDIDash, Warning, TEXT("Data/Dash/dash.json didn't read (%s): Dead Iron's default scales"), UTF8_TO_TCHAR(Err.c_str()));
	}
	if (!bWorks)
	{
		UE_LOG(LogDIDash, Error, TEXT("Data/Fix/works.json didn't read (%s): no dials in the cabs"), UTF8_TO_TCHAR(Err.c_str()));
	}
	FaceMaterial = LoadObject<UMaterialInterface>(nullptr, FaceMaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!FaceMaterial)
	{
		UE_LOG(LogDIDash, Error, TEXT("%s is missing (run Tools/dash/ue_build_dash.py): the cabs' dials have needles but no faces"), FaceMaterialPath);
	}
	HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIDashSubsystem::DrawPanel);
	// The hands-off check (-DIDashTest).
	ADIDashTest::StartIfAsked(&InWorld);
	ADICabPanTest::StartIfAsked(&InWorld);   // (-DICabPanTest=<kind>: her engine's left and right in the cab)
}

void UDIDashSubsystem::Deinitialize()
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	Rigs.Reset();
	Super::Deinitialize();
}

UTexture2D* UDIDashSubsystem::FacesOf(const FString& Kind)
{
	if (TObjectPtr<UTexture2D>* Have = Faces.Find(Kind)) return Have->Get();
	// Painted once per kind (her rev counter's scale is her own), with its smaller mips so the figures
	// don't shimmer from the seat.
	DeadIronDash::Atlas A;
	DeadIronDash::Paint(Tuning.For(DashStd(Kind)), A, 256);
	UTexture2D* T = UTexture2D::CreateTransient(A.Width(), A.Height(), PF_R8G8B8A8, FName(*FString::Printf(TEXT("DIDialFaces_%s"), *Kind)));
	if (!T) return nullptr;
	T->SRGB = true;
	T->Filter = TF_Trilinear;
	T->AddressX = TA_Clamp;
	T->AddressY = TA_Clamp;
	FTexturePlatformData* PD = T->GetPlatformData();
	{
		void* Mip = PD->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Mip, A.Rgba.data(), A.Rgba.size());
		PD->Mips[0].BulkData.Unlock();
	}
	std::vector<uint8_t> Level = A.Rgba, Next;
	int32 W = A.Width(), H = A.Height();
	while (W > 8 && H > 8)
	{
		DeadIronDash::HalfSize(Level, W, H, Next);
		W /= 2;
		H /= 2;
		FTexture2DMipMap* M = new FTexture2DMipMap();
		M->SizeX = W;
		M->SizeY = H;
		M->SizeZ = 1;
		PD->Mips.Add(M);
		M->BulkData.Lock(LOCK_READ_WRITE);
		void* Data = M->BulkData.Realloc(int64(Next.size()));
		FMemory::Memcpy(Data, Next.data(), Next.size());
		M->BulkData.Unlock();
		Level.swap(Next);
	}
	T->UpdateResource();
	Faces.Add(Kind, T);
	return T;
}

UTexture2D* UDIDashSubsystem::NeedlePaint()
{
	if (NeedleTex) return NeedleTex;
	// Solid cream, 4 x 4 (sRGB, as the faces are painted).
	const FColor C = NeedleCream.ToFColor(true);
	UTexture2D* T = UTexture2D::CreateTransient(4, 4, PF_R8G8B8A8, TEXT("DIDialNeedle"));
	if (!T) return nullptr;
	T->SRGB = true;
	T->Filter = TF_Bilinear;
	FTexturePlatformData* PD = T->GetPlatformData();
	uint8* Px = static_cast<uint8*>(PD->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
	for (int32 i = 0; i < 16; i++)
	{
		Px[i * 4 + 0] = C.R;
		Px[i * 4 + 1] = C.G;
		Px[i * 4 + 2] = C.B;
		Px[i * 4 + 3] = 255;
	}
	PD->Mips[0].BulkData.Unlock();
	T->UpdateResource();
	NeedleTex = T;
	return T;
}

void UDIDashSubsystem::Tick(float DeltaTime)
{
	if (!bLoaded) return;
	const UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return;
	// (Gone trucks' rigs go with them.)
	for (auto It = Rigs.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	for (ADITruck* T : Trucks->AllTrucks())
	{
		if (!IsValid(T) || !T->Sim() || T->IsTrailer()) continue;
		FRig* R = Rigs.Find(T);
		if (!R)
		{
			Fit(T);
			R = Rigs.Find(T);
		}
		if (R) Update(T, *R, DeltaTime);
	}
}

void UDIDashSubsystem::Fit(ADITruck* T)
{
	const FString Kind = T->Kind.ToString().ToLower();
	FRig& R = Rigs.Add(T);
	R.Kind = Kind;
	const DeadIronSim::Json* K = Works.Get(DashStd(Kind));
	if (!K || !DeadIronDash::LayoutFrom(*K, Tuning, Tuning.For(DashStd(Kind)), R.Layout))
	{
		UE_LOG(LogDIDash, Log, TEXT("%s (%s): no dash in Data/Fix/works.json, no dials"), *T->GetName(), *Kind);
		return;
	}
	const DeadIronDash::DashLayout& L = R.Layout;
	USceneComponent* Root = T->CabFrame();   // (turns over with a tilt cab)
	// The faces and lamps: one mesh, two sections (the faces, the lamps), both sides of each quad.
	UTexture2D* Tex = FacesOf(Kind);
	if (FaceMaterial && Tex)
	{
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(T, *FString::Printf(TEXT("DashDials")));
		PM->SetupAttachment(Root);
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PM->SetCastShadow(false);
		PM->RegisterComponent();
		DeadIronDash::Atlas Size;   // (only its tile layout: the quads' u, v)
		const std::vector<DeadIronDash::Quad> Qs = DeadIronDash::Quads(L, Size);
		const FVector N = LocalDir(L.Out);
		const FVector Tangent = LocalDir(L.Right);
		for (int32 Section = 0; Section < 2; Section++)
		{
			TArray<FVector> Pos, Nrm;
			TArray<FVector2D> Uv;
			TArray<int32> Tri;
			TArray<FLinearColor> Col;
			TArray<FProcMeshTangent> Tan;
			for (const DeadIronDash::Quad& Q : Qs)
			{
				if (Q.bLamp != (Section == 1)) continue;
				const int32 B = Pos.Num();
				// (The speedometer's bezel: each quad its own way out; the faces and lamps look at the driver.)
				FVector QN = N;
				if (Q.bBezel)
				{
					const DeadIronSim::V3 Qn = (Q.P[1] - Q.P[0]).Cross(Q.P[3] - Q.P[0]);
					const DeadIronSim::V3 Mid = (Q.P[0] + Q.P[2]) * 0.5 - L.Faces[DeadIronDash::Speed].Middle;
					QN = LocalDir(Qn.Dot(Mid) + Qn.Dot(L.Out) * 1e-3 >= 0.0 ? Qn : Qn * -1.0).GetSafeNormal();
				}
				for (int32 c = 0; c < 4; c++)
				{
					Pos.Add(Local(T, Q.P[c]));
					Nrm.Add(QN);
					Uv.Add(FVector2D(Q.U[c], Q.V[c]));
					Col.Add(Section == 0 ? FLinearColor::White : FLinearColor(0.f, 0.f, 0.f, 0.35f));   // (rgb: glow; a: how light its picture is lit)
					Tan.Add(FProcMeshTangent(Tangent, false));
				}
				// (Both windings: whichever way the frame's mirror turns them, the driver's side is drawn.)
				Tri.Append({B, B + 1, B + 2, B, B + 2, B + 3, B, B + 2, B + 1, B, B + 3, B + 2});
			}
			PM->CreateMeshSection_LinearColor(Section, Pos, Tri, Nrm, Uv, Col, Tan, false);
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(FaceMaterial, PM);
			Mid->SetTextureParameterValue(TEXT("Face"), Tex);
			PM->SetMaterial(Section, Mid);
			if (Section == 0) R.FaceLook = Mid;
			else
			{
				R.LampLook = Mid;
				R.LampPos = Pos;
				R.LampNormal = Nrm;
				R.LampUv = Uv;
			}
		}
		R.Faces = PM;
	}
	else if (!bWarnedMaterial)
	{
		bWarnedMaterial = true;
		UE_LOG(LogDIDash, Error, TEXT("The dials' faces can't be drawn (material %s, faces %s)"), FaceMaterial ? TEXT("found") : TEXT("missing"), Tex ? TEXT("painted") : TEXT("not painted"));
	}
	// The needles: each on a pivot at its face's middle, turned in the dash's plane. The pivot's x is the
	// dash's right, y out at the driver, z up the dash's face (a proper turn: z cross x is y).
	// (Drawn by the game in the faces' material, cream and lit with the faces: not the engine's cube, which
	// the release's placeholder check rightly counts as grey-box.)
	UTexture2D* NeedleTexNow = NeedlePaint();
	UMaterialInstanceDynamic* NeedleMid = nullptr;
	if (FaceMaterial && NeedleTexNow)
	{
		NeedleMid = UMaterialInstanceDynamic::Create(FaceMaterial, T);
		NeedleMid->SetTextureParameterValue(TEXT("Face"), NeedleTexNow);
		R.NeedleLook = NeedleMid;
	}
	const FVector X = LocalDir(L.Right), Y = LocalDir(L.Out), Z = LocalDir(L.Up);
	const FQuat Base = FQuat(FMatrix(X, Y, Z, FVector::ZeroVector));
	for (int32 d = 0; d < DeadIronDash::DialCount; d++)
	{
		USceneComponent* P = NewObject<USceneComponent>(T, *FString::Printf(TEXT("DashNeedlePivot%d"), d));
		P->SetupAttachment(Root);
		P->SetRelativeLocationAndRotation(Local(T, L.Pivot[d]), Base);
		P->RegisterComponent();
		R.Pivot[d] = P;
		R.Base[d] = Base;
		if (!NeedleMid) continue;
		AddNeedle(T, P, FString::Printf(TEXT("DashNeedle%d"), d), L.Faces[d].Radius, L.NeedleLength[d], NeedleMid);
	}
	UE_LOG(LogDIDash, Log, TEXT("%s (%s): dials fitted on her dash%s"), *T->GetName(), *Kind, R.Faces.IsValid() ? TEXT("") : TEXT(" (needles only)"));
}

UProceduralMeshComponent* UDIDashSubsystem::AddNeedle(ADITruck* T, USceneComponent* P, const FString& Name, double Rad, double Length, UMaterialInterface* Look)
{
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(T, MakeUniqueObjectName(T, UProceduralMeshComponent::StaticClass(), FName(*Name)));
	M->SetupAttachment(P);
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M->SetCastShadow(false);
	M->RegisterComponent();
	// (Dead Iron's: 4.5 mm wide, 2 mm thick, 0.86 of the radius long, its middle 0.3 of the radius up; cm.)
	const FVector Mid(0.0, 0.0, Rad * 0.3 * 100.0);
	const FVector Half(0.225, 0.1, Length * 50.0);
	TArray<FVector> Pos, Nrm;
	TArray<FVector2D> Uv;
	TArray<int32> Tri;
	TArray<FLinearColor> Col;
	TArray<FProcMeshTangent> Tan;
	// A box: each side its own four corners, wound to face out.
	for (int32 Axis = 0; Axis < 3; Axis++)
		for (int32 Sgn = -1; Sgn <= 1; Sgn += 2)
		{
			FVector N = FVector::ZeroVector;
			N[Axis] = Sgn;
			const int32 Ua = (Axis + 1) % 3, Va = (Axis + 2) % 3;
			const int32 B = Pos.Num();
			const float Us[4] = {-1, 1, 1, -1}, Vs[4] = {-1, -1, 1, 1};
			for (int32 c = 0; c < 4; c++)
			{
				FVector V = FVector::ZeroVector;
				V[Axis] = Sgn * Half[Axis];
				V[Ua] = Us[c] * Half[Ua];
				V[Va] = Vs[c] * Half[Va];
				Pos.Add(Mid + V);
				Nrm.Add(N);
				Uv.Add(FVector2D(0.5, 0.5));
				Col.Add(FLinearColor::White);
				FVector Tg = FVector::ZeroVector;
				Tg[Ua] = 1.0;
				Tan.Add(FProcMeshTangent(Tg, false));
			}
			// (Wound one way for each side; the faces' material is two-sided either way.)
			if (Sgn > 0) Tri.Append({B, B + 2, B + 1, B, B + 3, B + 2});
			else Tri.Append({B, B + 1, B + 2, B, B + 2, B + 3});
		}
	M->CreateMeshSection_LinearColor(0, Pos, Tri, Nrm, Uv, Col, Tan, false);
	M->SetMaterial(0, Look);
	return M;
}

void UDIDashSubsystem::Readings(const ADITruck* T, float Out[DeadIronDash::DialCount], uint8& Lamps, bool& bMaster) const
{
	bMaster = T->ShownControls().bMaster;
	Out[DeadIronDash::Revs] = FMath::Abs(T->ShownRpm());
	// The speedometer, off its cable (no electrics): her back axle's turning (Sim/Dash SpeedoMph).
	Out[DeadIronDash::Speed] = float(SpeedoOf(T));
	const UDIFixComponent* F = T->FindComponentByClass<UDIFixComponent>();
	if (F)
	{
		const FDIFixView& V = F->View();
		Out[DeadIronDash::Oil] = V.GaugeOil;
		Out[DeadIronDash::Water] = V.GaugeWater;
		Out[DeadIronDash::Volts] = V.GaugeVolts;
		Out[DeadIronDash::Fuel] = V.GaugeFuel;
		Lamps = bMaster ? V.Lamps : 0;
	}
	else
	{
		// (No fixing on her: the electric gauges dead, as with the master off.)
		Out[DeadIronDash::Oil] = 0.f;
		Out[DeadIronDash::Water] = 40.f;
		Out[DeadIronDash::Volts] = 0.f;
		Out[DeadIronDash::Fuel] = 0.f;
		Lamps = 0;
	}
}

double UDIDashSubsystem::SpeedoOf(const ADITruck* T)
{
	if (!T || !T->Sim()) return 0.0;
	const DeadIronSim::TruckSim& Sim = *T->Sim();
	const FDITruckSnap& S = T->ShownSnap();
	std::vector<double> Spin;
	std::vector<bool> Front;
	const size_t N = FMath::Min(size_t(S.Spin.Num()), Sim.Kit().Mounts.size());
	Spin.reserve(N);
	Front.reserve(N);
	for (size_t i = 0; i < N; i++)
	{
		Spin.push_back(double(S.Spin[int32(i)]));
		Front.push_back(Sim.Kit().Mounts[i].Front);
	}
	return DeadIronDash::SpeedoMph(Spin, Front, Sim.Spec().Wheel.Radius);
}

void UDIDashSubsystem::Update(ADITruck* T, FRig& R, float Dt)
{
	// Only near a camera: a needle 40 m off is a speck.
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (PC && PC->PlayerCameraManager && FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), T->GetActorLocation()) > TurnWithin * TurnWithin) return;
	float Read[DeadIronDash::DialCount];
	uint8 Lamps = 0;
	bool bMaster = false;
	Readings(T, Read, Lamps, bMaster);
	UpdateGauges(T, R, Dt, bMaster);
	if (!R.Layout.bHas) return;
	const DeadIronDash::DialTuning& K = Tuning.For(DashStd(R.Kind));
	for (int32 d = 0; d < DeadIronDash::DialCount; d++)
	{
		const double Want = DeadIronDash::Share(DeadIronDash::EDial(d), Read[d], K);
		R.Now[d] = float(DeadIronDash::Ease(R.Now[d], Want, Dt, Tuning.Ease));
		if (USceneComponent* P = R.Pivot[d].Get())
		{
			// Anticlockwise as the driver sees it is a turn about the pivot's y (out at him) the other way.
			const double A = -DeadIronDash::NeedleAngle(R.Now[d]);
			P->SetRelativeRotation(R.Base[d] * FQuat(FVector(0.0, 1.0, 0.0), A));
		}
	}
	// The faces lit by the panel lamps with the master switch on; each warning lamp as its gauge says.
	const int32 State = (bMaster ? 8 : 0) | Lamps;
	if (State == R.LitState) return;
	R.LitState = State;
	if (UMaterialInstanceDynamic* M = R.FaceLook.Get())
	{
		M->SetScalarParameterValue(TEXT("Glow"), bMaster ? float(Tuning.PanelLit) : 0.f);
	}
	if (UMaterialInstanceDynamic* M = R.NeedleLook.Get())
	{
		M->SetScalarParameterValue(TEXT("Glow"), bMaster ? float(Tuning.PanelLit) : 0.f);
	}
	if (UMaterialInstanceDynamic* M = R.LampLook.Get()) M->SetScalarParameterValue(TEXT("Glow"), 6.f);
	if (UProceduralMeshComponent* PM = R.Faces.Get())
	{
		TArray<FLinearColor> Col;
		for (int32 l = 0; l < DeadIronDash::LampCount; l++)
		{
			// Lit, the lamp's colour; dark, a faint tint of it (Dead Iron's 0.16 of it).
			const bool bOn = (Lamps & (1 << l)) != 0;
			const FLinearColor C = FLinearColor(LampColour[l]) * (bOn ? 1.f : 0.05f);
			for (int32 c = 0; c < 4; c++) Col.Add(FLinearColor(C.R, C.G, C.B, 0.35f));
		}
		PM->UpdateMeshSection_LinearColor(1, R.LampPos, R.LampNormal, R.LampUv, Col, TArray<FProcMeshTangent>());
	}
}

// ---- (V4) the gauges her upgrade parts carry ----

void UDIDashSubsystem::FitGauges(ADITruck* T, FRig& R, const TArray<FName>& Parts)
{
	for (const TWeakObjectPtr<USceneComponent>& C : R.GaugeBits)
		if (USceneComponent* Bit = C.Get()) Bit->DestroyComponent();
	R.GaugeBits.Reset();
	R.Gauges.Reset();
	R.GaugeFaces = nullptr;
	R.GaugeLook = nullptr;
	R.GaugeNeedleLook = nullptr;
	R.GaugeParts = Parts;
	R.WorkingIn = 0.f;
	if (Parts.Num() == 0) return;
	USceneComponent* Root = T->CabFrame();   // (turns over with a tilt cab)
	UTexture2D* Tex = FacesOf(R.Kind);
	UTexture2D* NeedleTexNow = NeedlePaint();
	if (!FaceMaterial || !Tex || !NeedleTexNow) return;
	// Each face looks back at the driver: in her design frame right is +x, up +y, out at him +z (unless its
	// place gives it a facing).
	DeadIronDash::Atlas Size;   // (only its tile layout)
	TArray<FVector> Pos, Nrm;
	TArray<FVector2D> Uv;
	TArray<int32> Tri;
	TArray<FLinearColor> Col;
	TArray<FProcMeshTangent> Tan;
	UMaterialInstanceDynamic* NeedleMid = UMaterialInstanceDynamic::Create(FaceMaterial, T);
	NeedleMid->SetTextureParameterValue(TEXT("Face"), NeedleTexNow);
	for (const FDIUpgradeGauge& G : T->UpgradeGauges())
	{
		DeadIronDash::EDial Id;
		if (!Parts.Contains(G.Part) || !DeadIronDash::GaugeOf(G.Dial, Id)) continue;
		DeadIronDash::GaugeSpot Spot;
		Spot.Id = Id;
		Spot.Middle = V3(-G.At.x, G.At.y, -G.At.z);   // (vehicle.json's frame to her design frame)
		Spot.Radius = G.Radius;
		// (A gauge set in a leaning dash panel, the Surveyor III's air gauge, faces along its panel.)
		if (G.bFacing) DeadIronDash::FaceAlong(Spot, V3(-G.Facing.x, G.Facing.y, -G.Facing.z));
		const FVector GX = LocalDir(Spot.Right), GY = LocalDir(Spot.Out), GZ = LocalDir(Spot.Up);
		const FQuat GBase = FQuat(FMatrix(GX, GY, GZ, FVector::ZeroVector));
		const DeadIronDash::Quad Q = DeadIronDash::GaugeQuad(Spot, Size, Tuning);
		const int32 B = Pos.Num();
		for (int32 c = 0; c < 4; c++)
		{
			Pos.Add(Local(T, Q.P[c]));
			Nrm.Add(GY);
			Uv.Add(FVector2D(Q.U[c], Q.V[c]));
			Col.Add(FLinearColor::White);
			Tan.Add(FProcMeshTangent(GX, false));
		}
		Tri.Append({B, B + 1, B + 2, B, B + 2, B + 3, B, B + 2, B + 1, B, B + 3, B + 2});
		FRig::FGauge Rig;
		Rig.Part = G.Part;
		Rig.Id = Id;
		Rig.Base = GBase;
		USceneComponent* P = NewObject<USceneComponent>(T, MakeUniqueObjectName(T, USceneComponent::StaticClass(), FName(*FString::Printf(TEXT("UpGaugePivot_%s"), *G.Part.ToString()))));
		P->SetupAttachment(Root);
		P->SetRelativeLocationAndRotation(Local(T, DeadIronDash::GaugePivot(Spot, Tuning)), GBase);
		P->RegisterComponent();
		Rig.Pivot = P;
		R.GaugeBits.Add(P);
		R.GaugeBits.Add(AddNeedle(T, P, FString::Printf(TEXT("UpGaugeNeedle_%s"), *G.Part.ToString()), G.Radius, DeadIronDash::GaugeNeedleLength(Spot), NeedleMid));
		R.Gauges.Add(Rig);
	}
	if (Pos.Num() == 0) return;
	UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(T, MakeUniqueObjectName(T, UProceduralMeshComponent::StaticClass(), TEXT("UpGaugeFaces")));
	PM->SetupAttachment(Root);
	PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PM->SetCastShadow(false);
	PM->RegisterComponent();
	PM->CreateMeshSection_LinearColor(0, Pos, Tri, Nrm, Uv, Col, Tan, false);
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(FaceMaterial, PM);
	Mid->SetTextureParameterValue(TEXT("Face"), Tex);
	PM->SetMaterial(0, Mid);
	R.GaugeFaces = PM;
	R.GaugeBits.Add(PM);
	R.GaugeLook = Mid;
	R.GaugeNeedleLook = NeedleMid;
	UE_LOG(LogDIDash, Log, TEXT("%s: %d upgrade gauge(s) fitted"), *T->GetName(), R.Gauges.Num());
}

void UDIDashSubsystem::UpdateGauges(ADITruck* T, FRig& R, float Dt, bool bMaster)
{
	// The gauge parts on her now (her teardown shows and hides them).
	TArray<FName> Parts;
	for (const FDIUpgradeGauge& G : T->UpgradeGauges())
	{
		const TObjectPtr<UStaticMeshComponent>* M = T->PartMeshes().Find(G.Part);
		if (M && *M && (*M)->IsVisible()) Parts.AddUnique(G.Part);
	}
	if (Parts != R.GaugeParts) FitGauges(T, R, Parts);
	if (R.Gauges.Num() == 0) return;
	R.WorkingIn -= Dt;
	if (R.WorkingIn <= 0.f)
	{
		R.WorkingIn = 0.5f;
		const UDIVehicleUpgradeSubsystem* Ups = UDIVehicleUpgradeSubsystem::Get(this);
		R.GaugeWorking = Ups ? Ups->WorkingParts(T) : TSet<FName>();
	}
	const DeadIronDash::DialTuning& K = Tuning.For(DashStd(R.Kind));
	for (FRig::FGauge& G : R.Gauges)
	{
		// The tilt gauge is a pendulum (no wire) and the air gauge a Bourdon tube on her air line (V3 M7b, a part
		// of her own, not an upgrade); the others are electric, dead with her master off.
		const bool bWorks = G.Id == DeadIronDash::Air || (R.GaugeWorking.Contains(G.Part) && (G.Id == DeadIronDash::Tilt || bMaster));
		double Reading = 0.0;
		if (G.Id == DeadIronDash::Tilt)
		{
			// Her lean to her right (her right side down), degrees.
			const FVector Right = T->GetActorTransform().TransformVectorNoScale(LocalDir(V3(1, 0, 0)));
			Reading = bWorks ? -FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Right.Z, -1.0, 1.0))) : 0.0;
		}
		else if (G.Id == DeadIronDash::OilTemp)
		{
			const UDIFixComponent* F = T->FindComponentByClass<UDIFixComponent>();
			Reading = bWorks && F ? F->View().GaugeOilTemp : 40.0;
		}
		else if (G.Id == DeadIronDash::Air)
		{
			const UDIFixComponent* F = T->FindComponentByClass<UDIFixComponent>();
			Reading = F ? F->View().GaugeAir : 0.0;
		}
		else if (G.Id == DeadIronDash::Wade)
		{
			// How high the water stands up her (her body's line, or over her tyres' feet).
			double Deep = T->WaterLine();
			for (const FDIDrawnWheel& Wh : T->Wheels()) Deep = FMath::Max(Deep, double(Wh.WaterDepth));
			Reading = bWorks ? Deep : 0.0;
		}
		const double Want = DeadIronDash::Share(G.Id, Reading, K);
		G.Now = float(DeadIronDash::Ease(G.Now, Want, Dt, Tuning.Ease));
		if (USceneComponent* P = G.Pivot.Get())
			P->SetRelativeRotation(G.Base * FQuat(FVector(0.0, 1.0, 0.0), -DeadIronDash::NeedleAngle(G.Now)));
	}
	const float Glow = bMaster ? float(Tuning.PanelLit) : 0.f;
	if (UMaterialInstanceDynamic* M = R.GaugeLook.Get()) M->SetScalarParameterValue(TEXT("Glow"), Glow);
	if (UMaterialInstanceDynamic* M = R.GaugeNeedleLook.Get()) M->SetScalarParameterValue(TEXT("Glow"), Glow);
}

int32 UDIDashSubsystem::UpgradeGaugeCount(const ADITruck* T) const
{
	const FRig* R = Rigs.Find(T);
	return R && R->GaugeFaces.IsValid() ? R->Gauges.Num() : 0;
}

float UDIDashSubsystem::UpgradeGaugeShare(const ADITruck* T, int32 Dial) const
{
	if (const FRig* R = Rigs.Find(T))
		for (const FRig::FGauge& G : R->Gauges)
			if (int32(G.Id) == Dial) return G.Now;
	return -1.f;
}

bool UDIDashSubsystem::HasDials(const ADITruck* T, FString& Why) const
{
	const FRig* R = Rigs.Find(T);
	if (!R) { Why = TEXT("not fitted (yet)"); return false; }
	if (!R->Layout.bHas) { Why = FString::Printf(TEXT("no dash for her kind (%s) in Data/Fix/works.json"), *R->Kind); return false; }
	if (!R->Faces.IsValid()) { Why = TEXT("no faces (M_DIDialFace missing? run Tools/dash/ue_build_dash.py)"); return false; }
	for (int32 d = 0; d < DeadIronDash::DialCount; d++)
		if (!R->Pivot[d].IsValid()) { Why = FString::Printf(TEXT("needle %d missing"), d); return false; }
	return true;
}

float UDIDashSubsystem::NeedleShare(const ADITruck* T, int32 Dial) const
{
	const FRig* R = Rigs.Find(T);
	return R && Dial >= 0 && Dial < DeadIronDash::DialCount ? R->Now[Dial] : -1.f;
}

bool UDIDashSubsystem::PanelLit(const ADITruck* T) const
{
	const FRig* R = Rigs.Find(T);
	return R && R->LitState >= 8;
}

bool UDIDashSubsystem::NeedleWorld(const ADITruck* T, int32 Dial, FVector& Middle, FVector& Tip) const
{
	const FRig* R = Rigs.Find(T);
	if (!R || !R->Layout.bHas || Dial < 0 || Dial >= DeadIronDash::DialCount || !T->Sim()) return false;
	const FTransform F = T->DesignFrame();
	Middle = F.TransformPosition(DITruckFrame::ToUnreal(R->Layout.Faces[Dial].Middle));
	Tip = F.TransformPosition(DITruckFrame::ToUnreal(DeadIronDash::NeedleTip(R->Layout, DeadIronDash::EDial(Dial), R->Now[Dial])));
	return true;
}

// ---- the HUD's panel ----

void UDIDashSubsystem::DrawPanel(AHUD* Hud, UCanvas* Canvas)
{
	APlayerController* PC = Hud ? Hud->GetOwningPlayerController() : nullptr;
	ADITruck* T = PC ? Cast<ADITruck>(PC->GetPawn()) : nullptr;
	if (!Canvas || !T || !T->Sim() || T->IsTrailer() || PC->bShowMouseCursor)
	{
		if (!T) Said.Reset();
		return;
	}
	UFont* Small = FDIStyle::Font(EDIFace::Value);
	UFont* Big = FDIStyle::Font(EDIFace::Label);
	if (!Small || !Big) return;
	if (HudTruck.Get() != T)
	{
		HudTruck = T;
		for (float& N : HudNow) N = 0.f;
	}
	const float K = FMath::Max(0.75f, Canvas->ClipY / 1080.f);
	const float Cx = Canvas->ClipX * 0.5f;
	const float Bottom = Canvas->ClipY - 16.f * K;

	// The cells: what she is in, side by side, centred at the bottom.
	const DeadIronSim::TruckSim& Sim = *T->Sim();
	const FDITruckControls& C = T->ShownControls();
	DeadIronDash::DriveIn In;
	In.Gear = C.Gear;
	In.Range = C.Range;
	In.bFourWD = C.bFourWD;
	In.bDiffLock = C.bDiffLock;
	In.bHandbrake = C.bHandbrake;
	In.Wheels = int32(Sim.Kit().Mounts.size());
	In.bTracked = Sim.Spec().Tracked;
	In.Mph = int32(FMath::RoundToInt(SpeedoOf(T)));
	const std::vector<DeadIronDash::Cell> Cells = DeadIronDash::Cells(In);
	const float CellW = 96.f * K, CellH = 50.f * K, CellGap = 8.f * K;
	const float RowW = Cells.size() * CellW + (Cells.size() - 1) * CellGap;
	const float CellTop = Bottom - CellH;
	Said.Reset();
	for (size_t i = 0; i < Cells.size(); i++)
	{
		const DeadIronDash::Cell& Cl = Cells[i];
		const float X = Cx - RowW * 0.5f + i * (CellW + CellGap);
		FCanvasTileItem Back(FVector2D(X, CellTop), FVector2D(CellW, CellH), FLinearColor(0.f, 0.f, 0.f, 0.68f));
		Back.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Back);
		const FLinearColor Edge = Cl.bWarn ? FLinearColor(1.f, 0.62f, 0.12f, 0.95f) : FLinearColor(0.95f, 0.75f, 0.35f, 0.45f);
		FCanvasTileItem Top(FVector2D(X, CellTop), FVector2D(CellW, 2.f * K), Edge);
		Top.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Top);
		const FString Label = UTF8_TO_TCHAR(Cl.Label.c_str()), Value = UTF8_TO_TCHAR(Cl.Value.c_str());
		Said.Add(Label + TEXT(" ") + Value);
		float W = 0.f, H = 0.f;
		const float Ls = 0.85f * K, Vs = 1.15f * K;
		Canvas->StrLen(Small, Label, W, H);
		FCanvasTextItem L(FVector2D(X + (CellW - W * Ls) * 0.5f, CellTop + 5.f * K), FText::FromString(Label), Small, FLinearColor(0.8f, 0.78f, 0.7f));
		L.Scale = FVector2D(Ls, Ls);
		Canvas->DrawItem(L);
		Canvas->StrLen(Big, Value, W, H);
		FCanvasTextItem V(FVector2D(X + (CellW - W * Vs) * 0.5f, CellTop + CellH - H * Vs - 4.f * K), FText::FromString(Value), Big,
			Cl.bWarn ? FLinearColor(1.f, 0.72f, 0.25f) : FLinearColor::White);
		V.Scale = FVector2D(Vs, Vs);
		V.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.9f));
		Canvas->DrawItem(V);
	}

	// The dials over the cells, as her cab's (the same faces), centred: the four small ones, then her revs
	// and her speedometer.
	float Read[DeadIronDash::DialCount];
	uint8 Lamps = 0;
	bool bMaster = false;
	Readings(T, Read, Lamps, bMaster);
	const DeadIronDash::DialTuning& Kt = Tuning.For(DashStd(T->Kind.ToString().ToLower()));
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 1.f / 60.f;
	const float Rs = 30.f * K, Rb = 42.f * K, DGap = 10.f * K;
	const float DialsW = 4.f * 2.f * Rs + 2.f * 2.f * Rb + 5.f * DGap;
	const float Mid = CellTop - 10.f * K - Rb;
	UTexture2D* Tex = FacesOf(T->Kind.ToString().ToLower());
	float X = Cx - DialsW * 0.5f;
	for (int32 d = 0; d < DeadIronDash::DialCount; d++)
	{
		const bool bBig = d == DeadIronDash::Revs || d == DeadIronDash::Speed;
		const float R = bBig ? Rb : Rs;
		const FVector2D At(X + R, bBig ? Mid : Mid + (Rb - Rs));
		X += 2.f * R + DGap;
		HudNow[d] = float(DeadIronDash::Ease(HudNow[d], DeadIronDash::Share(DeadIronDash::EDial(d), Read[d], Kt), Dt, Tuning.Ease));
		if (Tex && Tex->GetResource())
		{
			double U0 = 0, V0 = 0, U1 = 1, V1 = 1;
			DeadIronDash::Atlas Layout;
			Layout.TileUv(DeadIronDash::TileOf(DeadIronDash::EDial(d)), U0, V0, U1, V1);
			FCanvasTileItem Face(At - FVector2D(R, R), Tex->GetResource(), FVector2D(2.f * R, 2.f * R), FVector2D(U0, V0), FVector2D(U1, V1),
				bMaster ? FLinearColor::White : FLinearColor(0.75f, 0.75f, 0.75f));
			Face.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Face);
		}
		const double A = DeadIronDash::NeedleAngle(HudNow[d]);
		const FVector2D Dir(-FMath::Sin(A), -FMath::Cos(A));
		FCanvasLineItem Needle(At - Dir * (R * 0.13f), At + Dir * (R * 0.73f));
		Needle.SetColor(NeedleCream);
		Needle.LineThickness = FMath::Max(2.f, 2.5f * K);
		Canvas->DrawItem(Needle);
		// Its warning lamp over it (oil, water, volts).
		if (d < DeadIronDash::LampCount)
		{
			const bool bOn = (Lamps & (1 << d)) != 0;
			const float Lr = 5.f * K;
			FCanvasTileItem Lamp(FVector2D(At.X - Lr, At.Y - R - 3.f * K - 2.f * Lr), FVector2D(2.f * Lr, 2.f * Lr),
				bOn ? FLinearColor(LampColour[d]) : FLinearColor(0.08f, 0.08f, 0.08f, 0.8f));
			Lamp.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Lamp);
		}
	}
	float PanelTop = Mid - Rb - 16.f * K;

	// In water: how deep up her, and a warning while her air intake is under (her engine is drinking it).
	const FDITruckSnap& S = T->ShownSnap();
	if (S.WaterLineCm > 0)
	{
		const FString Wet = S.WadingCm > 0 ? FString::Printf(TEXT("WATER AT HER AIR INTAKE: back off, slow down   (water %d cm up her)"), int32(S.WaterLineCm))
										   : FString::Printf(TEXT("Wading: water %d cm up her%s"), int32(S.WaterLineCm), S.BowCm > 10 ? TEXT(", bow wave building: slow down") : TEXT(""));
		float W = 0.f, H = 0.f;
		const float Ws = 1.1f * K;
		Canvas->StrLen(Small, Wet, W, H);
		FCanvasTextItem Line(FVector2D(Cx - W * Ws * 0.5f, PanelTop - H * Ws), FText::FromString(Wet), Small,
			S.WadingCm > 0 ? FLinearColor(1.f, 0.25f, 0.2f) : FLinearColor(0.5f, 0.85f, 1.f));
		Line.Scale = FVector2D(Ws, Ws);
		Line.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.9f));
		Canvas->DrawItem(Line);
		PanelTop -= H * Ws + 4.f * K;
	}
	PanelBox = FBox2D(FVector2D(Cx - FMath::Max(RowW, DialsW) * 0.5f, PanelTop), FVector2D(Cx + FMath::Max(RowW, DialsW) * 0.5f, Bottom));
	// The prompts' band above it.
	FDIPrompts::ReserveBottom(Canvas->ClipY - PanelTop + 6.f * K);
}
