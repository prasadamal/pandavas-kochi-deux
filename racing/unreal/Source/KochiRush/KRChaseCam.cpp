// Kochi Rush (Unreal prototype) - chase camera.
#include "KRChaseCam.h"
#include "KRCar.h"
#include "KRTypes.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"

AKRChaseCam::AKRChaseCam()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;   // follow the car after physics has moved it
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	SetRootComponent(Camera);
	Camera->bConstrainAspectRatio = false;
}

bool AKRChaseCam::IsBehind(const FVector& PM) const
{
	return FVector::DotProduct(PM - KR::M(GetActorLocation()), GetActorForwardVector()) < 0.0;
}

void AKRChaseCam::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Target) return;
	const double Dt = FMath::Max((double)DeltaSeconds, 1e-4);
	const FVector TPos = Target->PosM();
	const FVector TFwd = Target->GetActorForwardVector(), TUp = Target->GetActorUpVector();
	FVector Flat(TFwd.X, TFwd.Y, 0);
	if (Flat.SizeSquared() < 1e-4) Flat = FVector::ForwardVector;
	Flat.Normalize();
	const double CarYaw = FMath::Atan2(Flat.Y, Flat.X);
	const bool bSnap = SnapFrames > 0;
	if (bSnap) { Yaw = CarYaw; SnapFrames--; }
	const double K = 1.0 - FMath::Exp(-(Target->bDrifting ? 3.5 : 6.0) * Dt);
	Yaw += FMath::FindDeltaAngleRadians(Yaw, CarYaw) * K;
	const FVector CamFwd(FMath::Cos(Yaw), FMath::Sin(Yaw), 0);
	const double Spd = FMath::Abs(Target->FwdSpeed);
	double Dist = 7.0 + Spd * 0.035, Height = 2.4 + Spd * 0.006;
	if (Mode == 1) { Dist *= 0.7; Height *= 0.8; }
	FVector Desired = TPos - CamFwd * Dist + FVector(0, 0, Height);
	FVector Look = TPos + CamFwd * 5.0 + FVector(0, 0, 1.1);
	if (Mode == 2)
	{
		Desired = TPos + TUp * 1.05 + TFwd * 0.6;
		Look = Desired + TFwd * 10.0;
		Pos = Desired;
	}
	else if (bSnap)
	{
		Pos = Desired;
	}
	else
	{
		Pos = FMath::Lerp(Pos, Desired, 1.0 - FMath::Exp(-10.0 * Dt));
		Pos.Z = FMath::Max(Pos.Z, TPos.Z + 0.8);   // never dip into the road
	}
	FVector ShakeOff = FVector::ZeroVector;
	if (Shake > 0)
	{
		Shake = FMath::Max(0.0, Shake - Dt * 1.8);
		ShakeOff = FMath::VRand() * FMath::FRand() * Shake * 0.35;
	}
	if (Target->bBoosting) ShakeOff += FVector(FMath::FRandRange(-1.0, 1.0), FMath::FRandRange(-1.0, 1.0), 0) * 0.03;
	const FVector Eye = Pos + ShakeOff;
	SetActorLocationAndRotation(KR::CM(Eye), (Look + ShakeOff * 0.5 - Eye).Rotation());

	// field of view: the other builds use a vertical FOV; Unreal's is horizontal
	const double WantFov = 64.0 + Spd * 0.22 + (Target->bBoosting ? 10.0 : 0.0);
	Fov = FMath::Lerp(Fov, FMath::Clamp(WantFov, 60.0, 98.0), 1.0 - FMath::Exp(-4.0 * Dt));
	double Aspect = 16.0 / 9.0;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.Y > 1.0) Aspect = Size.X / Size.Y;
	}
	const double HFov = 2.0 * FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Fov) * 0.5) * Aspect));
	Camera->SetFieldOfView((float)FMath::Min(HFov, 150.0));
}
