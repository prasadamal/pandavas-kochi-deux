// Kochi Rush (Unreal prototype) - all sound is synthesised into a procedural sound wave:
// engine note from a fake gearbox, tyre squeal, boost roar and a two-tone siren.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KREngineAudio.generated.h"

class UAudioComponent;
class USoundWaveProcedural;
class AKRCar;

UCLASS()
class AKREngineAudio : public AActor
{
	GENERATED_BODY()

public:
	AKREngineAudio();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY() TObjectPtr<AKRCar> Car;
	UPROPERTY() TObjectPtr<UAudioComponent> Audio;
	UPROPERTY() TObjectPtr<USoundWaveProcedural> Wave;
	double SirenLevel = 0;   // 0..1, set by the game from the nearest police car
	int32 Gear = 1;

private:
	static constexpr int32 Rate = 22050;
	double Rpm = 900, SirenT = 0;
	double Ph = 0, Ph2 = 0, SirenPh = 0, NoiseLp = 0, SquealLp = 0;
	FRandomStream Rng = FRandomStream(1234);
	TArray<int16> Buffer;
};
