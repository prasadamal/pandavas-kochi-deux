// Kochi Rush (Unreal prototype) - civilian traffic.
#include "KRTraffic.h"
#include "KRCar.h"
#include "KRChaseCam.h"
#include "KRGameMode.h"
#include "KRWorld.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"

AKRTrafficCar::AKRTrafficCar()
{
	PrimaryActorTick.bCanEverTick = false;
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	SetRootComponent(Box);
	Box->SetCollisionProfileName(TEXT("PhysicsActor"));
	Box->SetCollisionObjectType(ECC_PhysicsBody);
	Box->SetHiddenInGame(true);
}

FVector AKRTrafficCar::PosM() const
{
	return KR::M(GetActorTransform().TransformPosition(KR::CM(-BoxCenter)));
}

FVector AKRTrafficCar::VelM() const
{
	return KR::M(Box->GetPhysicsLinearVelocity());
}

AKRTraffic::AKRTraffic()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
}

void AKRTraffic::Setup(AKRGameMode* InGame)
{
	Game = InGame;
	const FKRData& D = InGame->Data;
	Slick = NewObject<UPhysicalMaterial>(this);
	Slick->Friction = 0.f;
	Slick->bOverrideFrictionCombineMode = true;
	Slick->FrictionCombineMode = EFrictionCombineMode::Min;
	Rough = NewObject<UPhysicalMaterial>(this);
	Rough->Friction = 0.7f;

	TArray<FLinearColor> Paints;
	for (int32 K = 0; K + 2 < D.PaintTraffic.Num(); K += 3) Paints.Add(KR::C(D.PaintTraffic, K));
	FRandomStream Rng(7);
	for (const FKRPath& Path : D.Paths)
	{
		if (Path.Kind != TEXT("traffic") || Path.Pts.Num() < 2) continue;
		double Length = 0;
		for (int32 K = 0; K < Path.Pts.Num(); K++) Length += FVector::Dist(Path.Pts[K], Path.Pts[(K + 1) % Path.Pts.Num()]);
		const bool bRing = Path.Name.StartsWith(TEXT("ring"));
		const int32 Count = (int32)(Length / (bRing ? 95.0 : 120.0));
		for (int32 N = 0; N < Count; N++)
		{
			FString Model = TEXT("hatch");
			const double R = Rng.FRand();
			if (bRing && R < 0.14) Model = TEXT("bus");
			else if (bRing && R < 0.26) Model = TEXT("truck");
			else if (R < 0.55) Model = TEXT("auto");
			const int32 Start = ((int32)((double)N / Count * Path.Pts.Num()) + Rng.RandRange(0, 3)) % Path.Pts.Num();
			FLinearColor Col = Paints.Num() ? Paints[Rng.RandRange(0, Paints.Num() - 1)] : FLinearColor::White;
			if (Model == TEXT("auto")) Col = FLinearColor(0.95f, 0.75f, 0.1f);
			else if (Model == TEXT("bus"))
			{
				const FLinearColor Bus[3] = { FLinearColor(0.85f, 0.2f, 0.1f), FLinearColor(0.1f, 0.45f, 0.3f), FLinearColor(0.9f, 0.9f, 0.85f) };
				Col = Bus[Rng.RandRange(0, 2)];
			}
			if (const FKRCarSpec* Spec = D.Car(Model))
				Spawn(*Spec, &Path.Pts, Start, Path.Speed * (0.85 + 0.25 * Rng.FRand()), Col);
		}
	}
}

void AKRTraffic::Spawn(const FKRCarSpec& Spec, const TArray<FVector>* Pts, int32 Start, double Speed, const FLinearColor& Paint)
{
	AKRGameMode* G = Game.Get();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AKRTrafficCar* C = GetWorld()->SpawnActor<AKRTrafficCar>(AKRTrafficCar::StaticClass(), FTransform::Identity, P);
	// the box reaches down to the road (traffic has no suspension)
	const FVector S = Spec.ColliderS, Pc = Spec.ColliderP;
	const double TopZ = Pc.Z + S.Z * 0.5;
	C->BoxCenter = FVector(Pc.X, Pc.Y, (TopZ + 0.05) * 0.5);
	C->Box->SetBoxExtent(KR::CM(FVector(S.X, S.Y, TopZ - 0.05)) * 0.5);
	C->Box->SetMassOverrideInKg(NAME_None, (float)Spec.Mass, true);
	C->Box->SetPhysMaterialOverride(Slick);
	C->Box->SetSimulatePhysics(true);
	const FVector Off = KR::CM(-C->BoxCenter);

	UMaterialInstanceDynamic* PaintMat = KRWorld::NewMaterial(C, *G->Data.Mat(TEXT("paint")));
	KRWorld::SetColor(PaintMat, Paint);
	PaintMat->SetScalarParameterValue(TEXT("Metallic"), 0.2f);
	KRWorld::FOverrides Ov;
	Ov.Add(TEXT("paint"), PaintMat);
	UProceduralMeshComponent* Body = KRWorld::AddMesh(C, C->Box, Spec.Parts, G->Mats, &Ov, TEXT("BodyMesh"));
	Body->SetRelativeLocation(Off);
	for (const FKRWheel& W : Spec.Wheels)
	{
		UProceduralMeshComponent* WM = KRWorld::AddMesh(C, C->Box, G->Data.Wheel, G->Mats);
		WM->SetRelativeLocation(KR::CM(W.P) + Off);
		WM->SetRelativeScale3D(FVector(W.R, W.W, W.R));
		C->WheelMeshes.Add(WM);
	}
	C->Pts = Pts;
	C->Speed = Speed;
	C->V = Speed;
	C->Len = S.X;
	C->R = Spec.Wheels.Num() ? Spec.Wheels[0].R : 0.35;
	Place(C, Start);
	Cars.Add(C);
}

void AKRTraffic::Place(AKRTrafficCar* C, int32 Index)
{
	const TArray<FVector>& Pts = *C->Pts;
	const FVector A = Pts[Index], B = Pts[(Index + 1) % Pts.Num()];
	const FVector Dir = (B - A).GetSafeNormal();
	const FRotator Rot = KR::Rot(KR::Yaw(Dir));
	const FVector Loc = KR::CM(A + FVector(0, 0, 0.05)) + Rot.RotateVector(KR::CM(C->BoxCenter));
	C->SetActorLocationAndRotation(Loc, Rot, false, nullptr, ETeleportType::ResetPhysics);
	C->Box->SetPhysicsLinearVelocity(KR::CM(Dir * C->Speed));
	C->Box->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	C->Box->SetPhysMaterialOverride(Slick);
	C->I = (Index + 1) % Pts.Num();
	C->V = C->Speed;
	C->bWrecked = false;
	C->Blocked = 0;
}

void AKRTraffic::Wreck(AKRTrafficCar* C, AKRCar* By, double Rel, const FVector& VelChange)
{
	if (!C || C->bWrecked) return;
	C->bWrecked = true;
	C->Respawn = 9.0;
	C->Box->SetPhysMaterialOverride(Rough);
	C->Box->AddImpulse(KR::CM(VelChange), NAME_None, true);
	C->Box->AddAngularImpulseInRadians(FVector(FMath::FRandRange(-1.2, 1.2), FMath::FRandRange(-1.2, 1.2), FMath::FRandRange(-0.6, 0.6)), NAME_None, true);
	if (Game.IsValid()) Game->OnTakedown(C, By, Rel);
}

void AKRTraffic::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Game.IsValid() || !Game->Player) return;
	const double Dt = FMath::Clamp((double)DeltaSeconds, 1e-4, 1.0 / 30.0);
	const FVector Pp = Game->Player->PosM();
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_Vehicle);
	Obj.AddObjectTypesToQuery(ECC_PhysicsBody);
	for (AKRTrafficCar* C : Cars)
	{
		if (C->bWrecked)
		{
			C->Respawn -= Dt;
			if (C->Respawn <= 0 && FVector::Dist(C->PosM(), Pp) > 90.0 && !Visible(C->PosM())) RespawnFar(C, Pp);
			continue;
		}
		const TArray<FVector>& Pts = *C->Pts;
		const int32 N = Pts.Num();
		const FVector Pos = C->PosM();
		for (int32 K = 0; K < 4; K++)
			if (FVector::Dist2D(Pts[C->I], Pos) < 5.0) C->I = (C->I + 1) % N;
		FVector Dir = Pts[(C->I + 1) % N] - Pos;
		Dir.Z = 0;
		Dir = Dir.GetSafeNormal();
		const FVector Fwd = C->GetActorForwardVector();
		const FVector From = Pos + FVector(0, 0, 0.9) + Fwd * (C->Len * 0.5 + 0.3);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(KRTraffic), false, C);
		const bool bBlocked = GetWorld()->LineTraceTestByObjectType(KR::CM(From), KR::CM(From + Fwd * 13.0), Obj, Q);
		double Want = C->Speed;
		if (bBlocked) { C->Blocked += Dt; Want = C->Blocked < 5.0 ? 0.0 : 3.0; }
		else C->Blocked = 0;
		C->V = FMath::FInterpConstantTo(C->V, Want, Dt, Want < C->V ? 9.0 : 3.5);
		const FVector Lv = C->VelM();
		C->Box->SetPhysicsLinearVelocity(KR::CM(FVector(Dir.X * C->V, Dir.Y * C->V, FMath::Min(Lv.Z, 2.0))));
		// stay upright and turn towards the lane
		const FRotator Rot = C->GetActorRotation();
		if (FMath::Abs(Rot.Pitch) > 2.0 || FMath::Abs(Rot.Roll) > 2.0)
			C->SetActorRotation(FRotator(0, Rot.Yaw, 0), ETeleportType::TeleportPhysics);
		const double Ang = FMath::Atan2(FVector::CrossProduct(Fwd, Dir).Z, FVector::DotProduct(Fwd, Dir));
		C->Box->SetPhysicsAngularVelocityInRadians(FVector(0, 0, Ang * 5.0));
		if (Pos.Z < -2.0 || FVector::Dist(Pos, Pts[C->I]) > 30.0) RespawnFar(C, Pp);
		C->Spin += C->V * Dt / C->R;
		for (USceneComponent* W : C->WheelMeshes)
			W->SetRelativeRotation(FRotator(-FMath::RadiansToDegrees(FMath::Fmod(C->Spin, 2.0 * PI)), 0, 0));
	}
}

bool AKRTraffic::Visible(const FVector& PM) const
{
	if (!Game.IsValid() || !Game->Cam) return false;
	const FVector CamPos = KR::M(Game->Cam->GetActorLocation());
	const FVector D = PM - CamPos;
	const double Dist = D.Size();
	return Dist < 260.0 && FVector::DotProduct(D.GetSafeNormal(), Game->Cam->GetActorForwardVector()) > 0.35;
}

void AKRTraffic::RespawnFar(AKRTrafficCar* C, const FVector& PlayerPos)
{
	const TArray<FVector>& Pts = *C->Pts;
	for (int32 T = 0; T < 12; T++)
	{
		const int32 Idx = FMath::RandRange(0, Pts.Num() - 1);
		if (FVector::Dist(Pts[Idx], PlayerPos) > 110.0 && !Visible(Pts[Idx])) { Place(C, Idx); return; }
	}
}

void AKRTraffic::Nearby(const FVector& P, double Radius, TArray<AKRTrafficCar*>& Out) const
{
	Out.Reset();
	for (AKRTrafficCar* C : Cars)
		if (!C->bWrecked && FVector::DistSquared(C->PosM(), P) < Radius * Radius) Out.Add(C);
}
