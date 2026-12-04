// Kochi Rush (Unreal prototype) - civilian traffic: physics bodies steered along lane loops by
// setting their velocity; a hard hit turns one into a free physics wreck that respawns later.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KRTypes.h"
#include "KRTraffic.generated.h"

class UBoxComponent;
class UPhysicalMaterial;
class AKRGameMode;
class AKRCar;

UCLASS()
class AKRTrafficCar : public AActor
{
	GENERATED_BODY()

public:
	AKRTrafficCar();

	UPROPERTY() TObjectPtr<UBoxComponent> Box;
	TArray<USceneComponent*> WheelMeshes;
	const TArray<FVector>* Pts = nullptr;
	int32 I = 0;
	double Speed = 10, V = 10, Respawn = 0, Blocked = 0, Len = 4, R = 0.35, Spin = 0;
	bool bWrecked = false;
	FVector BoxCenter;   // car frame, metres

	FVector PosM() const;
	FVector VelM() const;
};

UCLASS()
class AKRTraffic : public AActor
{
	GENERATED_BODY()

public:
	AKRTraffic();
	void Setup(AKRGameMode* InGame);
	virtual void Tick(float DeltaSeconds) override;
	void Wreck(AKRTrafficCar* Car, AKRCar* By, double Rel, const FVector& VelChange);
	void Nearby(const FVector& P, double Radius, TArray<AKRTrafficCar*>& Out) const;

	UPROPERTY() TArray<TObjectPtr<AKRTrafficCar>> Cars;

private:
	void Spawn(const FKRCarSpec& Spec, const TArray<FVector>* Pts, int32 Start, double Speed, const FLinearColor& Paint);
	void Place(AKRTrafficCar* C, int32 Index);
	void RespawnFar(AKRTrafficCar* C, const FVector& PlayerPos);
	bool Visible(const FVector& PM) const;

	TWeakObjectPtr<AKRGameMode> Game;
	UPROPERTY() TObjectPtr<UPhysicalMaterial> Slick;
	UPROPERTY() TObjectPtr<UPhysicalMaterial> Rough;
};
