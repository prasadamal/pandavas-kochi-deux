// Kochi Rush (Unreal prototype) - road graph (A*) and the AI driver used by rivals and police.
// Plain C++ (no UObjects); positions in metres on Unreal axes.
#pragma once

#include "CoreMinimal.h"

class AKRCar;
class UWorld;

struct FKRRoadGraph
{
	TArray<FVector> Nodes;
	TArray<TArray<int32>> Adj;

	void Setup(const TArray<FVector>& InNodes, const TArray<int32>& Edges);
	int32 Nearest(const FVector& P) const;
	TArray<FVector> Path(const FVector& From, const FVector& To) const;
	void RoadPoseNear(const FVector& P, FVector& OutPos, FRotator& OutRot) const;
	int32 SpawnNode(const FVector& P, double DMin, double DMax, const FVector& PreferDir) const;
};

struct FKRAIDriver
{
	AKRCar* Car = nullptr;
	AKRCar* Target = nullptr;
	const FKRRoadGraph* Graph = nullptr;
	FString Mode = TEXT("path");      // path / chase / idle
	TArray<FVector> Pts;
	bool bClosed = true;
	int32 Idx = 0;
	double LaneOffset = 0, Cruise = 30, CornerSpeed = 15;

	void SetPath(const TArray<FVector>& InPts, bool bInClosed);
	void Step(double Dt);
	bool StuckTooLong() const { return StuckCount >= 3; }
	void ClearStuck() { StuckCount = 0; Reverse = 0; }

private:
	TArray<FVector> ChasePts;
	int32 ChaseIdx = 0;
	double Repath = 0, Stuck = 0, Reverse = 0;
	int32 StuckCount = 0;

	void Follow(const TArray<FVector>& P, bool bPathClosed, int32& I, double Top, FVector& OutGoal, double& OutDesired);
	void DriveTo(FVector Goal, double Desired, double Dt);
	FVector AvoidOffset() const;
	bool LineOfSight(const FVector& Tp) const;
};
