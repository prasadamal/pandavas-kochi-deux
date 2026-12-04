// Kochi Rush (Unreal prototype) - world.json data, shared with the Godot and Unity builds.
// The file is in Godot's frame (x east, y up, z south, metres). Unreal: X north, Y east, Z up,
// centimetres. Gameplay code here works in metres on Unreal axes and converts at the edges.
#pragma once

#include "CoreMinimal.h"

namespace KR
{
	/** File position (Godot frame, metres) -> Unreal axes, metres. */
	inline FVector V(const TArray<double>& A, int32 K = 0) { return FVector(-A[K + 2], A[K], A[K + 1]); }
	/** Unreal metres -> centimetres and back. */
	inline FVector CM(const FVector& M) { return M * 100.0; }
	inline FVector M(const FVector& Cm) { return Cm * 0.01; }
	/** Compass heading (0 = north, 90 = east) and pitch (+ = nose up) as an Unreal rotator. */
	inline FRotator Rot(double Yaw, double Pitch = 0.0) { return FRotator(Pitch, Yaw, 0.0); }
	/** Box sizes in the file's local axes (x right, y up, z length) -> Unreal local (X length, Y right, Z up). */
	inline FVector Size(const TArray<double>& S) { return FVector(S[2], S[0], S[1]); }
	inline FLinearColor C(const TArray<double>& A, int32 K = 0) { return FLinearColor((float)A[K], (float)A[K + 1], (float)A[K + 2]); }
	/** Heading of a direction on the ground, in degrees (Unreal yaw). */
	inline double Yaw(const FVector& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
}

struct FKRPart { FString Mat; TArray<double> V; TArray<int32> I; };
struct FKRMatDef { FString Id; TArray<double> Color, Emit; double Rough = 0.5, Metal = 0.0, EmitStrength = 0.0; bool bTwoSided = false; };
struct FKRChunk { FString Name; TArray<FKRPart> Parts; };
struct FKRCollider { FVector P; FVector S; double Yaw = 0.0, Pitch = 0.0; };
struct FKRLight { FVector P; FLinearColor Color; double Range = 10.0, Energy = 1.0; };
struct FKRProp { FString Type; FVector P; double Yaw = 0.0; };
struct FKRPropType { FString Type; TArray<FKRPart> Parts; FVector S; double Mass = 10.0; };
struct FKRPath { FString Name, Kind; bool bClosed = true; double Speed = 10.0; TArray<FVector> Pts; };
struct FKRPose { FVector P; double Yaw = 0.0; };
struct FKRCheckpoint { FVector P; double Yaw = 0.0, W = 20.0; };
struct FKREvent
{
	FString Name, Kind;
	int32 Laps = 1;
	FKRPose Start;
	TArray<FKRCheckpoint> Checkpoints;
	TArray<FVector> Line;
	bool bClosed = false;
	TArray<FKRPose> Grid;
};
struct FKRTrap { FString Name; FVector P; double Yaw = 0.0, W = 20.0; };
struct FKRMinimapLine { double W = 10.0; bool bClosed = false; TArray<FVector2D> Pts; };   // file frame (x, z)
struct FKRWheel { FVector P; double R = 0.35, W = 0.25; bool bSteer = false, bDrive = false; };
struct FKRCarSpec
{
	FString Id;
	TArray<FKRPart> Parts;
	TArray<FKRWheel> Wheels;
	FVector ColliderP, ColliderS;
	double Mass = 1000.0;
	TArray<FVector> Head;
};
struct FKRTuning
{
	double Mass = 1250, MaxSpeed = 72, BoostMaxSpeed = 86, Accel = 13, BoostAccel = 9, Brake = 26, ReverseSpeed = 16;
	double Grip = 9, DriftGrip = 1.4, YawRateLow = 2.1, LatAccel = 21, DriftYawRate = 2.2, YawResponse = 7;
	double SuspensionRest = 0.28, SpringK = 42000, DamperC = 3600, Downforce = 2.2, AirGravity = 5, DragQuad = 0.0006;
	double CoastDecel = 1.5, BoostDrain = 0.22, DriftFill = 0.16, NearMissFill = 0.12, AirFill = 0.12, TakedownFill = 0.3;
};

struct FKRData
{
	double SunHeading = 0, SunElevation = 10, SunEnergy = 1;
	FLinearColor SunColor, SkyTop, SkyHorizon, SkyGround, SkyFog;
	TArray<FKRMatDef> Materials;
	TArray<double> PaintPlayer, PaintRival, PaintPolice, PaintTraffic;
	double WaterY = -1.2, WaterSize = 6000;
	TArray<FKRChunk> Chunks;
	TArray<FKRCollider> Colliders;
	TArray<FKRLight> Lights;
	TArray<FKRProp> Props;
	TArray<FKRPropType> PropTypes;
	TArray<FKRPath> Paths;
	TArray<FVector> GraphNodes;
	TArray<int32> GraphEdges;
	TArray<FKREvent> Events;
	TArray<FKRTrap> Traps;
	TArray<FKRMinimapLine> Minimap;
	FKRPose Spawn;
	TArray<FKRCarSpec> Cars;
	TArray<FKRPart> Wheel;
	FKRTuning Tuning;

	const FKRCarSpec* Car(const FString& Id) const { return Cars.FindByPredicate([&](const FKRCarSpec& C) { return C.Id == Id; }); }
	const FKRMatDef* Mat(const FString& Id) const { return Materials.FindByPredicate([&](const FKRMatDef& M) { return M.Id == Id; }); }

	/** Loads Content/KochiRush/Data/world.json. */
	bool Load(FString& OutError);
};
