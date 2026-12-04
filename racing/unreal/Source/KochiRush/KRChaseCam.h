// Kochi Rush (Unreal prototype) - chase camera with speed-based distance and field of view,
// drift lag and shake. C cycles: far chase, near chase, bumper.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KRChaseCam.generated.h"

class UCameraComponent;
class AKRCar;

UCLASS()
class AKRChaseCam : public AActor
{
	GENERATED_BODY()

public:
	AKRChaseCam();
	virtual void Tick(float DeltaSeconds) override;
	void Cycle() { Mode = (Mode + 1) % 3; }
	/** Jump straight to the target; holds for a few frames because teleports apply on the car's next tick. */
	void Snap() { SnapFrames = 3; }
	bool IsBehind(const FVector& PM) const;

	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<AKRCar> Target;
	int32 Mode = 0;
	double Shake = 0;

private:
	double Yaw = 0, Fov = 68;
	FVector Pos = FVector::ZeroVector;   // metres
	int32 SnapFrames = 3;
};
