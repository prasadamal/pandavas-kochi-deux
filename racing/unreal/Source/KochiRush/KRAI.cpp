// Kochi Rush (Unreal prototype) - road graph and AI driver.
#include "KRAI.h"
#include "KRCar.h"
#include "KRTypes.h"
#include "Engine/World.h"
#include "Algo/Reverse.h"

void FKRRoadGraph::Setup(const TArray<FVector>& InNodes, const TArray<int32>& Edges)
{
	Nodes = InNodes;
	Adj.SetNum(Nodes.Num());
	for (int32 K = 0; K + 1 < Edges.Num(); K += 2)
	{
		Adj[Edges[K]].Add(Edges[K + 1]);
		Adj[Edges[K + 1]].Add(Edges[K]);
	}
}

int32 FKRRoadGraph::Nearest(const FVector& P) const
{
	int32 Best = 0;
	double Bd = TNumericLimits<double>::Max();
	for (int32 K = 0; K < Nodes.Num(); K++)
	{
		const double D = FVector::DistSquared2D(Nodes[K], P);
		if (D < Bd) { Bd = D; Best = K; }
	}
	return Best;
}

TArray<FVector> FKRRoadGraph::Path(const FVector& From, const FVector& To) const
{
	const int32 S = Nearest(From), Goal = Nearest(To);
	TMap<int32, double> G;
	TMap<int32, int32> Came;
	TArray<int32> Open = { S };
	TSet<int32> Closed;
	G.Add(S, 0.0);
	while (Open.Num() > 0)
	{
		int32 Bi = 0;
		double Bf = TNumericLimits<double>::Max();
		for (int32 K = 0; K < Open.Num(); K++)
		{
			const double F = G[Open[K]] + FVector::Dist(Nodes[Open[K]], Nodes[Goal]);
			if (F < Bf) { Bf = F; Bi = K; }
		}
		const int32 Cur = Open[Bi];
		Open.RemoveAtSwap(Bi);
		if (Cur == Goal) break;
		Closed.Add(Cur);
		for (int32 N : Adj[Cur])
		{
			if (Closed.Contains(N)) continue;
			const double Ng = G[Cur] + FVector::Dist(Nodes[Cur], Nodes[N]);
			const double* Old = G.Find(N);
			if (!Old || Ng < *Old)
			{
				G.Add(N, Ng);
				Came.Add(N, Cur);
				Open.AddUnique(N);
			}
		}
	}
	TArray<FVector> Out;
	int32 C = Goal;
	Out.Add(Nodes[C]);
	while (const int32* Prev = Came.Find(C))
	{
		C = *Prev;
		Out.Add(Nodes[C]);
	}
	Algo::Reverse(Out);
	return Out;
}

void FKRRoadGraph::RoadPoseNear(const FVector& P, FVector& OutPos, FRotator& OutRot) const
{
	const int32 K = Nearest(P);
	FVector Dir = FVector::ForwardVector;
	if (Adj[K].Num() > 0)
	{
		Dir = Nodes[Adj[K][0]] - Nodes[K];
		Dir.Z = 0;
		Dir = Dir.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	}
	OutPos = Nodes[K] + FVector(0, 0, 0.6);
	OutRot = KR::Rot(KR::Yaw(Dir));
}

int32 FKRRoadGraph::SpawnNode(const FVector& P, double DMin, double DMax, const FVector& PreferDir) const
{
	int32 Best = -1;
	double Bs = -TNumericLimits<double>::Max();
	for (int32 K = 0; K < Nodes.Num(); K++)
	{
		const double D = FVector::Dist(Nodes[K], P);
		if (D < DMin || D > DMax) continue;
		const double Score = FVector::DotProduct((Nodes[K] - P).GetSafeNormal(), PreferDir) + FMath::FRand() * 0.5;
		if (Score > Bs) { Bs = Score; Best = K; }
	}
	return Best >= 0 ? Best : Nearest(P);
}

// ---------------------------------------------------------------------------

static int32 NextIdx(int32 I, int32 N, bool bClosed) { return bClosed ? (I + 1) % N : FMath::Min(I + 1, N - 1); }
static int32 AheadIdx(int32 I, int32 S, int32 N, bool bClosed) { return bClosed ? (I + S) % N : FMath::Min(I + S, N - 1); }

void FKRAIDriver::SetPath(const TArray<FVector>& InPts, bool bInClosed)
{
	Pts = InPts;
	bClosed = bInClosed;
	const FVector Pos = Car->PosM();
	double Bd = TNumericLimits<double>::Max();
	Idx = 0;
	for (int32 K = 0; K < Pts.Num(); K++)
	{
		const double D = FVector::DistSquared(Pts[K], Pos);
		if (D < Bd) { Bd = D; Idx = K; }
	}
}

void FKRAIDriver::Step(double Dt)
{
	if (!Car || Car->bDisabled) return;
	Car->AddBoost(0.05 * Dt);
	if (!Car->bControlsEnabled) { Stuck = 0; Reverse = 0; return; }
	if (Mode == TEXT("idle")) { Car->Throttle = 0; Car->Brake = 1; Car->Steer = 0; return; }
	if (Reverse > 0)
	{
		Reverse -= Dt;
		Car->Throttle = 0; Car->Brake = 1; Car->bHandbrake = false; Car->bBoostInput = false;
		return;
	}
	FVector Goal;
	double Desired;
	if (Mode == TEXT("chase") && Target)
	{
		const FVector Tp = Target->PosM();
		const double D = FVector::Dist(Car->PosM(), Tp);
		if (D < 70.0 && LineOfSight(Tp))
		{
			const double Lead = FMath::Clamp(D / 35.0, 0.15, 1.2);
			Goal = Tp + Target->VelM() * Lead;
			Desired = 95.0;
		}
		else
		{
			Repath -= Dt;
			if (Repath <= 0 || ChasePts.Num() < 2)
			{
				ChasePts = Graph->Path(Car->PosM(), Tp);
				ChasePts.Add(Tp);
				ChaseIdx = 0;
				Repath = 0.7;
			}
			Follow(ChasePts, false, ChaseIdx, 55.0, Goal, Desired);
		}
	}
	else
	{
		Follow(Pts, bClosed, Idx, Cruise, Goal, Desired);
	}
	DriveTo(Goal, Desired, Dt);
}

void FKRAIDriver::Follow(const TArray<FVector>& P, bool bPathClosed, int32& I, double Top, FVector& OutGoal, double& OutDesired)
{
	const int32 N = P.Num();
	const FVector Pos = Car->PosM();
	if (N == 0) { OutGoal = Pos; OutDesired = 0; return; }
	I = FMath::Clamp(I, 0, N - 1);
	for (int32 K = 0; K < 12; K++)
	{
		const int32 Nx = NextIdx(I, N, bPathClosed);
		if (Nx == I) break;
		if (FVector::DistSquared(Pos, P[Nx]) < FVector::DistSquared(Pos, P[I]) || FVector::Dist(Pos, P[I]) < 6.0) I = Nx;
		else break;
	}
	const double Spacing = FMath::Max(1.0, FVector::Dist(P[0], P[FMath::Min(1, N - 1)]));
	const double Look = 9.0 + FMath::Abs(Car->FwdSpeed) * 0.45;
	const int32 Gi = AheadIdx(I, FMath::CeilToInt32(Look / Spacing), N, bPathClosed);
	OutGoal = P[Gi];
	if (LaneOffset != 0)
	{
		const int32 Nb = NextIdx(Gi, N, bPathClosed);
		FVector D = Nb != Gi ? P[Nb] - P[Gi] : P[Gi] - P[FMath::Max(Gi - 1, 0)];
		D.Z = 0;
		// right of the direction of travel (Unreal: X forward, Y right)
		if (D.Size() > 0.01) OutGoal += FVector::CrossProduct(FVector::UpVector, D.GetSafeNormal()) * LaneOffset;
	}
	double Turn = 0;
	FVector D0 = P[NextIdx(I, N, bPathClosed)] - P[I];
	D0.Z = 0;
	if (D0.Size() > 0.01)
	{
		D0.Normalize();
		const int32 Steps = FMath::CeilToInt32((20.0 + FMath::Abs(Car->FwdSpeed) * 1.6) / Spacing);
		for (int32 S = 2; S < Steps; S += 2)
		{
			const int32 A = AheadIdx(I, S, N, bPathClosed), B = NextIdx(A, N, bPathClosed);
			if (A == B) break;
			FVector D1 = P[B] - P[A];
			D1.Z = 0;
			if (D1.Size() < 0.01) continue;
			Turn = FMath::Max(Turn, FMath::Acos(FMath::Clamp(FVector::DotProduct(D0, D1.GetSafeNormal()), -1.0, 1.0)));
		}
	}
	OutDesired = FMath::Lerp(Top, CornerSpeed, FMath::Clamp(Turn / 1.3, 0.0, 1.0));
	if (!bPathClosed && Gi == N - 1 && Mode != TEXT("chase")) OutDesired = FMath::Min(OutDesired, FVector::Dist(Pos, OutGoal) * 0.6);
}

void FKRAIDriver::DriveTo(FVector Goal, double Desired, double Dt)
{
	Goal += AvoidOffset();
	const FVector Local = Car->GetActorTransform().InverseTransformPosition(KR::CM(Goal));
	const double Ang = FMath::Atan2(Local.Y, Local.X);   // + = goal is to the right
	const double V = Car->FwdSpeed;
	Car->Steer = FMath::Clamp(Ang * 2.0, -1.0, 1.0);
	Car->bHandbrake = false;
	if (FMath::Abs(Ang) > 2.0 && V < 8.0)
	{
		Car->Throttle = 0; Car->Brake = 1; Car->Steer = -FMath::Sign(Ang);
		return;
	}
	if (V < Desired - 1.0) { Car->Throttle = 1; Car->Brake = 0; }
	else if (V > Desired + 3.0) { Car->Throttle = 0; Car->Brake = FMath::Clamp((V - Desired) / 12.0, 0.15, 1.0); }
	else { Car->Throttle = 0.35; Car->Brake = 0; }
	if (FMath::Abs(Ang) > 0.9 && V > 18.0)
	{
		Car->Throttle = 0.2;
		Car->bHandbrake = Mode == TEXT("chase");
	}
	Car->bBoostInput = FMath::Abs(Ang) < 0.12 && V > 20.0 && Car->Boost > 0.25 && Desired > V + 4.0;
	if (Car->Throttle > 0.5 && FMath::Abs(V) < 1.5)
	{
		Stuck += Dt;
		if (Stuck > 1.3) { Stuck = 0; StuckCount++; Reverse = 1.1; }
	}
	else
	{
		Stuck = FMath::Max(0.0, Stuck - Dt);
		if (FMath::Abs(V) > 8.0) StuckCount = 0;
	}
}

FVector FKRAIDriver::AvoidOffset() const
{
	// sideways nudge to steer around traffic and other cars (overtake on the right)
	UWorld* World = Car->GetWorld();
	const FVector Pos = Car->PosM();
	const FVector Fwd = Car->GetActorForwardVector(), Right = Car->GetActorRightVector();
	const double Reach = FMath::Clamp(FMath::Abs(Car->FwdSpeed) * 1.3, 12.0, 45.0);
	const bool bIgnoreTarget = Mode == TEXT("chase") && Target && FVector::Dist(Target->PosM(), Pos) < 45.0;
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_Vehicle);
	Obj.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(KRAvoid), false, Car);
	if (bIgnoreTarget) Q.AddIgnoredActor(Target);
	double BestD = TNumericLimits<double>::Max(), Side = 0;
	for (double Lat : { 0.0, -0.9, 0.9 })
	{
		const FVector From = Pos + FVector(0, 0, 0.8) + Fwd * 2.6 + Right * Lat;
		FHitResult Hit;
		if (World->LineTraceSingleByObjectType(Hit, KR::CM(From), KR::CM(From + Fwd * Reach), Obj, Q))
		{
			const double D = Hit.Distance * 0.01;
			if (D < BestD)
			{
				BestD = D;
				const AActor* A = Hit.GetActor();
				const FVector Other = A ? KR::M(A->GetActorLocation()) : KR::M(Hit.ImpactPoint);
				const double Hx = FVector::DotProduct(Other - Pos, Right);
				Side = FMath::Abs(Hx) > 0.4 ? -FMath::Sign(Hx) : 1.0;
			}
		}
	}
	if (BestD == TNumericLimits<double>::Max()) return FVector::ZeroVector;
	const double Strength = FMath::Clamp(1.3 - BestD / Reach, 0.3, 1.0);
	return Right * Side * 5.0 * Strength;
}

bool FKRAIDriver::LineOfSight(const FVector& Tp) const
{
	const FVector A = Car->PosM() + FVector(0, 0, 1.2), B = Tp + FVector(0, 0, 1.2);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(KRLos), false, Car);
	return !Car->GetWorld()->LineTraceTestByObjectType(KR::CM(A), KR::CM(B), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
}
