// Kochi Rush (Unreal prototype) - arcade car: ray-cast suspension on four wheels plus arcade
// handling applied to the body's velocity (grip, yaw-rate steering, drift, boost).
// Same algorithm and tuning numbers as the Godot and Unity versions; maths in metres.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "KRTypes.h"
#include "KRCar.generated.h"

class UBoxComponent;
class UProceduralMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPhysicalMaterial;
class AKRGameMode;

UCLASS()
class AKRCar : public APawn
{
	GENERATED_BODY()

public:
	AKRCar();

	void Setup(AKRGameMode* InGame, const FKRCarSpec& InSpec, const FKRTuning& InT, const FLinearColor& Paint, const FString& InRole);
	virtual void Tick(float DeltaSeconds) override;

	/** Moves the car (origin at road level, metres) on its next tick and stops it. */
	void Teleport(const FVector& PosM, const FRotator& Rot);
	void AddBoost(double A) { Boost = FMath::Clamp(Boost + A, 0.0, 1.0); }

	/** Car origin (between the wheels at road level) in metres. */
	FVector PosM() const;
	FVector VelM() const;
	double Kmh() const { return FMath::Abs(FwdSpeed) * 3.6; }

	UPROPERTY() TObjectPtr<UBoxComponent> Box;

	FKRCarSpec Spec;
	FKRTuning T;
	FString Role = TEXT("player");

	// inputs
	double Throttle = 0, Brake = 0, Steer = 0;
	bool bHandbrake = false, bBoostInput = false, bControlsEnabled = true;

	// state
	double Boost = 0.35;
	bool bBoosting = false, bDrifting = false, bGrounded = false, bDisabled = false, bSirenOn = false;
	double DriftDir = 0, DriftTime = 0, SlipDeg = 0, AirTime = 0, FwdSpeed = 0, SpeedMult = 1, Damage = 0;

protected:
	UFUNCTION()
	void OnBoxHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

private:
	struct FWheel
	{
		USceneComponent* Pivot = nullptr;
		UProceduralMeshComponent* Mesh = nullptr;
		FVector Pos;      // car frame, metres
		double R = 0.35, Comp = 0, Spin = 0;
		bool bSteer = false, bContact = false;
	};

	void Physics(double Dt);
	void UpdateDrift(double Dt, double St, double Vf);
	void Visuals(double Dt);
	void UpdateSmoke(double Dt);
	FVector ToWorldCm(const FVector& CarLocalM) const;

	TWeakObjectPtr<AKRGameMode> Game;
	TArray<FWheel> Wheels;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> WheelMeshes;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Flames;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Puffs;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> PuffMats;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TailMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SirenRed;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SirenBlue;
	UPROPERTY() TObjectPtr<UPhysicalMaterial> PhysMat;
	FLinearColor TailEmit, SirenREmit, SirenBEmit;
	TArray<double> PuffAge;
	int32 NextPuff = 0;
	double PuffTimer = 0;
	FVector PrevVel = FVector::ZeroVector;
	double Clock = 0, VisSteer = 0;
	bool bPendingTeleport = false;
	FVector TpPos;
	FRotator TpRot;
	TMap<TWeakObjectPtr<AActor>, double> HitCooldown;
};
