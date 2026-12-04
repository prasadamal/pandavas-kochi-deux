// Kochi Rush (Unreal prototype) - world.json loader.
#include "KRTypes.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	using FObj = TSharedPtr<FJsonObject>;
	using FArr = TArray<TSharedPtr<FJsonValue>>;

	const FArr& Arr(const FObj& O, const TCHAR* K)
	{
		static const FArr Empty;
		const FArr* A = nullptr;
		return O.IsValid() && O->TryGetArrayField(K, A) && A ? *A : Empty;
	}

	TArray<double> Nums(const FObj& O, const TCHAR* K)
	{
		TArray<double> R;
		const FArr& A = Arr(O, K);
		R.Reserve(A.Num());
		for (const auto& V : A) R.Add(V->AsNumber());
		return R;
	}

	TArray<int32> Ints(const FObj& O, const TCHAR* K)
	{
		TArray<int32> R;
		const FArr& A = Arr(O, K);
		R.Reserve(A.Num());
		for (const auto& V : A) R.Add((int32)V->AsNumber());
		return R;
	}

	double Num(const FObj& O, const TCHAR* K, double Def = 0.0)
	{
		double D = Def;
		if (O.IsValid()) O->TryGetNumberField(K, D);
		return D;
	}

	FString Str(const FObj& O, const TCHAR* K)
	{
		FString S;
		if (O.IsValid()) O->TryGetStringField(K, S);
		return S;
	}

	bool Bool(const FObj& O, const TCHAR* K)
	{
		bool B = false;
		if (O.IsValid()) O->TryGetBoolField(K, B);
		return B;
	}

	FObj Obj(const FObj& O, const TCHAR* K)
	{
		const FObj* P = nullptr;
		return O.IsValid() && O->TryGetObjectField(K, P) && P ? *P : FObj();
	}

	TArray<FVector> Points(const TArray<double>& F)
	{
		TArray<FVector> R;
		for (int32 K = 0; K + 2 < F.Num(); K += 3) R.Add(KR::V(F, K));
		return R;
	}

	TArray<FKRPart> Parts(const FObj& O, const TCHAR* K)
	{
		TArray<FKRPart> R;
		for (const auto& V : Arr(O, K))
		{
			const FObj P = V->AsObject();
			FKRPart Part;
			Part.Mat = Str(P, TEXT("mat"));
			Part.V = Nums(P, TEXT("v"));
			Part.I = Ints(P, TEXT("i"));
			R.Add(MoveTemp(Part));
		}
		return R;
	}

	FKRPose Pose(const FObj& O)
	{
		FKRPose P;
		P.P = KR::V(Nums(O, TEXT("p")));
		P.Yaw = Num(O, TEXT("yaw"));
		return P;
	}
}

bool FKRData::Load(FString& OutError)
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("KochiRush/Data/world.json");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("Cannot read %s"), *Path);
		return false;
	}
	FObj Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("world.json is not valid JSON");
		return false;
	}

	const FObj Sun = Obj(Root, TEXT("sun"));
	SunHeading = Num(Sun, TEXT("heading"));
	SunElevation = Num(Sun, TEXT("elevation"), 10.0);
	SunEnergy = Num(Sun, TEXT("energy"), 1.0);
	SunColor = KR::C(Nums(Sun, TEXT("color")));
	const FObj Sky = Obj(Root, TEXT("sky"));
	SkyTop = KR::C(Nums(Sky, TEXT("top")));
	SkyHorizon = KR::C(Nums(Sky, TEXT("horizon")));
	SkyGround = KR::C(Nums(Sky, TEXT("ground")));
	SkyFog = KR::C(Nums(Sky, TEXT("fog")));

	for (const auto& V : Arr(Root, TEXT("materials")))
	{
		const FObj O = V->AsObject();
		FKRMatDef M;
		M.Id = Str(O, TEXT("id"));
		M.Color = Nums(O, TEXT("color"));
		M.Emit = Nums(O, TEXT("emit"));
		M.Rough = Num(O, TEXT("rough"), 0.5);
		M.Metal = Num(O, TEXT("metal"));
		M.EmitStrength = Num(O, TEXT("emitStrength"));
		M.bTwoSided = Bool(O, TEXT("twoSided"));
		Materials.Add(MoveTemp(M));
	}

	const FObj Paints = Obj(Root, TEXT("paints"));
	PaintPlayer = Nums(Paints, TEXT("player"));
	PaintRival = Nums(Paints, TEXT("rival"));
	PaintPolice = Nums(Paints, TEXT("police"));
	PaintTraffic = Nums(Paints, TEXT("traffic"));

	const FObj Water = Obj(Root, TEXT("water"));
	WaterY = Num(Water, TEXT("y"), -1.2);
	WaterSize = Num(Water, TEXT("size"), 6000.0);

	for (const auto& V : Arr(Root, TEXT("chunks")))
	{
		const FObj O = V->AsObject();
		FKRChunk Ch;
		Ch.Name = Str(O, TEXT("name"));
		Ch.Parts = Parts(O, TEXT("parts"));
		Chunks.Add(MoveTemp(Ch));
	}
	for (const auto& V : Arr(Root, TEXT("colliders")))
	{
		const FObj O = V->AsObject();
		FKRCollider C;
		C.P = KR::V(Nums(O, TEXT("p")));
		C.S = KR::Size(Nums(O, TEXT("s")));
		C.Yaw = Num(O, TEXT("yaw"));
		C.Pitch = Num(O, TEXT("pitch"));
		Colliders.Add(C);
	}
	for (const auto& V : Arr(Root, TEXT("lights")))
	{
		const FObj O = V->AsObject();
		FKRLight L;
		L.P = KR::V(Nums(O, TEXT("p")));
		L.Color = KR::C(Nums(O, TEXT("c")));
		L.Range = Num(O, TEXT("range"), 10.0);
		L.Energy = Num(O, TEXT("energy"), 1.0);
		Lights.Add(L);
	}
	for (const auto& V : Arr(Root, TEXT("props")))
	{
		const FObj O = V->AsObject();
		FKRProp P;
		P.Type = Str(O, TEXT("type"));
		P.P = KR::V(Nums(O, TEXT("p")));
		P.Yaw = Num(O, TEXT("yaw"));
		Props.Add(P);
	}
	for (const auto& V : Arr(Root, TEXT("propTypes")))
	{
		const FObj O = V->AsObject();
		FKRPropType T;
		T.Type = Str(O, TEXT("type"));
		T.Parts = Parts(O, TEXT("parts"));
		T.S = KR::Size(Nums(O, TEXT("s")));
		T.Mass = Num(O, TEXT("mass"), 10.0);
		PropTypes.Add(MoveTemp(T));
	}
	for (const auto& V : Arr(Root, TEXT("paths")))
	{
		const FObj O = V->AsObject();
		FKRPath P;
		P.Name = Str(O, TEXT("name"));
		P.Kind = Str(O, TEXT("kind"));
		P.bClosed = Bool(O, TEXT("closed"));
		P.Speed = Num(O, TEXT("speed"), 10.0);
		P.Pts = Points(Nums(O, TEXT("pts")));
		Paths.Add(MoveTemp(P));
	}
	const FObj Graph = Obj(Root, TEXT("graph"));
	GraphNodes = Points(Nums(Graph, TEXT("nodes")));
	GraphEdges = Ints(Graph, TEXT("edges"));

	for (const auto& V : Arr(Root, TEXT("events")))
	{
		const FObj O = V->AsObject();
		FKREvent E;
		E.Name = Str(O, TEXT("name"));
		E.Kind = Str(O, TEXT("kind"));
		E.Laps = (int32)Num(O, TEXT("laps"), 1.0);
		E.Start = Pose(Obj(O, TEXT("start")));
		for (const auto& C : Arr(O, TEXT("checkpoints")))
		{
			const FObj CO = C->AsObject();
			FKRCheckpoint Cp;
			Cp.P = KR::V(Nums(CO, TEXT("p")));
			Cp.Yaw = Num(CO, TEXT("yaw"));
			Cp.W = Num(CO, TEXT("w"), 20.0);
			E.Checkpoints.Add(Cp);
		}
		E.Line = Points(Nums(O, TEXT("line")));
		E.bClosed = Bool(O, TEXT("closed"));
		for (const auto& G : Arr(O, TEXT("grid"))) E.Grid.Add(Pose(G->AsObject()));
		Events.Add(MoveTemp(E));
	}
	for (const auto& V : Arr(Root, TEXT("traps")))
	{
		const FObj O = V->AsObject();
		FKRTrap T;
		T.Name = Str(O, TEXT("name"));
		T.P = KR::V(Nums(O, TEXT("p")));
		T.Yaw = Num(O, TEXT("yaw"));
		T.W = Num(O, TEXT("w"), 20.0);
		Traps.Add(T);
	}
	for (const auto& V : Arr(Root, TEXT("minimap")))
	{
		const FObj O = V->AsObject();
		FKRMinimapLine L;
		L.W = Num(O, TEXT("w"), 10.0);
		L.bClosed = Bool(O, TEXT("closed"));
		const TArray<double> F = Nums(O, TEXT("pts"));
		for (int32 K = 0; K + 2 < F.Num(); K += 3) L.Pts.Add(FVector2D(F[K], F[K + 2]));
		Minimap.Add(MoveTemp(L));
	}
	Spawn = Pose(Obj(Root, TEXT("spawn")));

	for (const auto& V : Arr(Root, TEXT("cars")))
	{
		const FObj O = V->AsObject();
		FKRCarSpec S;
		S.Id = Str(O, TEXT("id"));
		S.Parts = Parts(O, TEXT("parts"));
		for (const auto& W : Arr(O, TEXT("wheels")))
		{
			const FObj WO = W->AsObject();
			FKRWheel Wh;
			Wh.P = KR::V(Nums(WO, TEXT("p")));
			Wh.R = Num(WO, TEXT("r"), 0.35);
			Wh.W = Num(WO, TEXT("w"), 0.25);
			Wh.bSteer = Bool(WO, TEXT("steer"));
			Wh.bDrive = Bool(WO, TEXT("drive"));
			S.Wheels.Add(Wh);
		}
		const FObj Col = Obj(O, TEXT("collider"));
		S.ColliderP = KR::V(Nums(Col, TEXT("p")));
		S.ColliderS = KR::Size(Nums(Col, TEXT("s")));
		S.Mass = Num(O, TEXT("mass"), 1000.0);
		S.Head = Points(Nums(O, TEXT("head")));
		Cars.Add(MoveTemp(S));
	}
	Wheel = Parts(Root, TEXT("wheel"));

	const FObj T = Obj(Root, TEXT("tuning"));
	FKRTuning& U = Tuning;
	U.Mass = Num(T, TEXT("mass"), U.Mass);
	U.MaxSpeed = Num(T, TEXT("maxSpeed"), U.MaxSpeed);
	U.BoostMaxSpeed = Num(T, TEXT("boostMaxSpeed"), U.BoostMaxSpeed);
	U.Accel = Num(T, TEXT("accel"), U.Accel);
	U.BoostAccel = Num(T, TEXT("boostAccel"), U.BoostAccel);
	U.Brake = Num(T, TEXT("brake"), U.Brake);
	U.ReverseSpeed = Num(T, TEXT("reverseSpeed"), U.ReverseSpeed);
	U.Grip = Num(T, TEXT("grip"), U.Grip);
	U.DriftGrip = Num(T, TEXT("driftGrip"), U.DriftGrip);
	U.YawRateLow = Num(T, TEXT("yawRateLow"), U.YawRateLow);
	U.LatAccel = Num(T, TEXT("latAccel"), U.LatAccel);
	U.DriftYawRate = Num(T, TEXT("driftYawRate"), U.DriftYawRate);
	U.YawResponse = Num(T, TEXT("yawResponse"), U.YawResponse);
	U.SuspensionRest = Num(T, TEXT("suspensionRest"), U.SuspensionRest);
	U.SpringK = Num(T, TEXT("springK"), U.SpringK);
	U.DamperC = Num(T, TEXT("damperC"), U.DamperC);
	U.Downforce = Num(T, TEXT("downforce"), U.Downforce);
	U.AirGravity = Num(T, TEXT("airGravity"), U.AirGravity);
	U.DragQuad = Num(T, TEXT("dragQuad"), U.DragQuad);
	U.CoastDecel = Num(T, TEXT("coastDecel"), U.CoastDecel);
	U.BoostDrain = Num(T, TEXT("boostDrain"), U.BoostDrain);
	U.DriftFill = Num(T, TEXT("driftFill"), U.DriftFill);
	U.NearMissFill = Num(T, TEXT("nearMissFill"), U.NearMissFill);
	U.AirFill = Num(T, TEXT("airFill"), U.AirFill);
	U.TakedownFill = Num(T, TEXT("takedownFill"), U.TakedownFill);
	return Chunks.Num() > 0 && Cars.Num() > 0;
}
