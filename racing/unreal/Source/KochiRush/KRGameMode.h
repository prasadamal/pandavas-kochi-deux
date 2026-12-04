// Kochi Rush (Unreal prototype) - game loop: builds the world from world.json, spawns the cars
// and runs free roam, skill chains, police pursuits, speed traps and the two race events.
// Set as GlobalDefaultGameMode in Config/DefaultEngine.ini, so any map (even an empty one) works.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "KRTypes.h"
#include "KRAI.h"
#include "KRGameMode.generated.h"

class AKRCar;
class AKRChaseCam;
class AKRTraffic;
class AKRTrafficCar;
class AKREngineAudio;
class UMaterialInstanceDynamic;

UENUM()
enum class EKRMode : uint8 { Free, Countdown, Race, Results };

struct FKRPopup { FString Text; double T = 0; FLinearColor Col; };
struct FKRRacer { AKRCar* Car = nullptr; int32 Cp = 0, Lap = 0; bool bDone = false; double Time = 0; FString Name; };
struct FKRResultRow { FString Name; double Time = 0, Prog = 0; };

UCLASS()
class AKRGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKRGameMode();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void RestartPlayer(AController* NewPlayer) override {}

	// called by cars and traffic
	void OnCarHit(AKRCar* Car, AActor* Other, double Rel);
	void OnCrash(AKRCar* Car, double Impact);
	void OnLanded(AKRCar* Car, double AirTime);
	void OnTakedown(AKRTrafficCar* Body, AKRCar* By, double Rel);

	// read by the HUD
	int32 PlayerPosition() const;
	bool NextCheckpointPos(FVector& Out) const;

	FKRData Data;
	bool bLoaded = false;
	FKRRoadGraph Graph;
	UPROPERTY() TMap<FString, TObjectPtr<UMaterialInstanceDynamic>> Mats;
	UPROPERTY() TObjectPtr<AKRCar> Player;
	UPROPERTY() TObjectPtr<AKRChaseCam> Cam;
	UPROPERTY() TObjectPtr<AKRTraffic> Traffic;
	UPROPERTY() TObjectPtr<AKREngineAudio> Audio;
	UPROPERTY() TArray<TObjectPtr<AKRCar>> Cops;
	UPROPERTY() TArray<TObjectPtr<AKRCar>> Rivals;
	UPROPERTY() TObjectPtr<AActor> Gate;

	// score and skill chain
	int32 Score = 0, ChainCount = 0;
	double ChainPts = 0, ChainMult = 1, ChainTimer = 0, DriftAcc = 0;
	TArray<FKRPopup> Popups;
	FString Message, SubMessage, Prompt;
	double MessageT = 0;
	FLinearColor MessageCol = FLinearColor::White;
	bool bHelpVisible = true;

	// pursuit
	int32 Heat = 0;
	double PursuitTime = 0, Bounty = 0, EscapeMeter = 0, BustMeter = 0;

	// events
	EKRMode Mode = EKRMode::Free;
	const FKREvent* Event = nullptr;
	TArray<FKRRacer> Racers;
	double RaceTime = 0, Countdown = 0;
	TArray<FKRResultRow> Results;

private:
	struct FCopInfo { TArray<FVector> PatrolPath; double PatrolSpeed = 0; bool bExtra = false; double DisabledAt = 0; };

	AKRCar* MakeCar(const FString& Model, const FLinearColor& Paint, const FString& Role, const FVector& PosM, const FRotator& Rot);
	void SpawnProps();
	void SpawnCopOnPath(const FKRPath& Path);
	void SpawnChasingCop();
	void ReadInput(double RealDt);
	void PlayerInput(double Dt);

	void Flash(const FString& Text, const FLinearColor& Col, double Time = 2.0, const FString& Sub = FString());
	void PushPopup(const FString& Text, double T, const FLinearColor& Col);
	void AddSkill(const FString& Name, double Pts, const FLinearColor& Col = FLinearColor(1.f, 0.85f, 0.4f));
	void BankChain();
	void BreakChain(const FString& Reason);
	void UpdateSkills(double Dt);
	void DamageCop(AKRCar* Cop, double Amount);

	void UpdateFree();
	void OnStartPressed();
	void StartEvent(const FKREvent& Ev);
	void UpdateCountdown(double Dt);
	double Progress(const FKRRacer& R) const;
	void UpdateRace(double Dt);
	void PlaceGate();
	void FinishRace();
	void EndEvent();

	void StartPursuit(const FString& Reason);
	void UpdatePursuit(double Dt);
	void Busted();
	void Escaped();
	void EndPursuit();
	void RemoveCop(AKRCar* C);
	bool Los(const FVector& A, const FVector& B) const;
	bool Seen(const FVector& P) const;

	void UpdateHazards(double Dt);
	void ResetPlayer();

	TMap<AKRCar*, FKRAIDriver> AI;
	TMap<AKRCar*, FCopInfo> CopInfo;
	TMap<FString, double> TrapBest, TrapPrev;
	TMap<TWeakObjectPtr<AActor>, double> LastHitT;
	TMap<TWeakObjectPtr<AKRTrafficCar>, TPair<double, double>> NearPending;
	TMap<TWeakObjectPtr<AKRTrafficCar>, double> NearCd;
	TSet<TWeakObjectPtr<AActor>> Smashed;
	FLinearColor EventEmit = FLinearColor::White;
	double SpeedStreak = 0, WaterT = 0, FlipT = 0, SteerS = 0, Clock = 0, LastTakedown = -10, ResultsT = 0;
	bool bPaused = false, bViewSet = false;

	// input state, read once per frame
	double InThrottle = 0, InBrake = 0, InSteer = 0;
	bool bInHandbrake = false, bInBoost = false;
};
