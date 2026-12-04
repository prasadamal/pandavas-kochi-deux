// Kochi Rush (Unreal prototype) - game loop.
#include "KRGameMode.h"
#include "KRCar.h"
#include "KRChaseCam.h"
#include "KREngineAudio.h"
#include "KRHud.h"
#include "KRTraffic.h"
#include "KRWorld.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"

AKRGameMode::AKRGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;   // to read the unpause key
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	DefaultPawnClass = nullptr;
	HUDClass = AKRHud::StaticClass();
}

// ---------------------------------------------------------------------------
// setup
// ---------------------------------------------------------------------------

void AKRGameMode::BeginPlay()
{
	Super::BeginPlay();
	FString Err;
	if (!Data.Load(Err))
	{
		UE_LOG(LogTemp, Error, TEXT("Kochi Rush: %s"), *Err);
		return;
	}
	bLoaded = true;
	UWorld* W = GetWorld();
	for (const FKRMatDef& M : Data.Materials)
		if (M.Id == TEXT("event") && M.Emit.Num() >= 3) EventEmit = KR::C(M.Emit);
	KRWorld::BuildMaterials(this, Data, Mats);
	KRWorld::BuildEnvironment(W, Data);
	KRWorld::BuildWorld(W, Data, Mats);
	Graph.Setup(Data.GraphNodes, Data.GraphEdges);
	SpawnProps();

	Player = MakeCar(TEXT("coupe"), KR::C(Data.PaintPlayer), TEXT("player"), Data.Spawn.P + FVector(0, 0, 0.6), KR::Rot(Data.Spawn.Yaw));

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Cam = W->SpawnActor<AKRChaseCam>(AKRChaseCam::StaticClass(), FTransform::Identity, P);
	Cam->Target = Player;

	Traffic = W->SpawnActor<AKRTraffic>(AKRTraffic::StaticClass(), FTransform::Identity, P);
	Traffic->Setup(this);

	for (const FKRPath& Path : Data.Paths)
		if (Path.Kind == TEXT("patrol")) SpawnCopOnPath(Path);

	if (const TObjectPtr<UMaterialInstanceDynamic>* EvMat = Mats.Find(TEXT("event")))
		Gate = KRWorld::MakeGate(W, EvMat->Get());

	Audio = W->SpawnActor<AKREngineAudio>(AKREngineAudio::StaticClass(), FTransform::Identity, P);
	Audio->Car = Player;

	Flash(TEXT("KOCHI RUSH"), FLinearColor(1.f, 0.6f, 0.2f), 4.0, TEXT("Sunset in Fort Kochi. Find an orange marker to race."));
}

AKRCar* AKRGameMode::MakeCar(const FString& Model, const FLinearColor& Paint, const FString& Role, const FVector& PosM, const FRotator& Rot)
{
	const FKRCarSpec* Spec = Data.Car(Model);
	check(Spec);
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Loc = KR::CM(PosM) + Rot.RotateVector(KR::CM(Spec->ColliderP));
	AKRCar* Car = GetWorld()->SpawnActor<AKRCar>(AKRCar::StaticClass(), Loc, Rot, P);
	Car->Setup(this, *Spec, Data.Tuning, Paint, Role);
	return Car;
}

void AKRGameMode::SpawnProps()
{
	UWorld* W = GetWorld();
	for (const FKRProp& Prop : Data.Props)
	{
		const FKRPropType* Kind = Data.PropTypes.FindByPredicate([&](const FKRPropType& T) { return T.Type == Prop.Type; });
		if (!Kind) continue;
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* A = W->SpawnActor<AActor>(AActor::StaticClass(), KR::CM(Prop.P), KR::Rot(Prop.Yaw), P);
		UBoxComponent* Box = NewObject<UBoxComponent>(A, TEXT("Box"));
		A->SetRootComponent(Box);
		Box->SetBoxExtent(KR::CM(Kind->S) * 0.5);
		Box->SetCollisionProfileName(TEXT("PhysicsActor"));
		Box->SetCollisionObjectType(ECC_WorldDynamic);
		Box->SetWorldLocationAndRotation(KR::CM(Prop.P), KR::Rot(Prop.Yaw));
		A->AddInstanceComponent(Box);
		Box->RegisterComponent();
		Box->SetMassOverrideInKg(NAME_None, (float)Kind->Mass, true);
		Box->SetSimulatePhysics(true);
		KRWorld::AddMesh(A, Box, Kind->Parts, Mats);
		Box->PutRigidBodyToSleep();
		A->Tags.Add(TEXT("KRProp"));
	}
}

void AKRGameMode::SpawnCopOnPath(const FKRPath& Path)
{
	const int32 I = FMath::RandRange(0, Path.Pts.Num() - 1);
	const FVector Dir = (Path.Pts[(I + 1) % Path.Pts.Num()] - Path.Pts[I]).GetSafeNormal();
	AKRCar* Cop = MakeCar(TEXT("police"), KR::C(Data.PaintPolice), TEXT("police"), Path.Pts[I] + FVector(0, 0, 0.6), KR::Rot(KR::Yaw(Dir)));
	FKRAIDriver Ai;
	Ai.Car = Cop;
	Ai.Graph = &Graph;
	Ai.Cruise = Path.Speed;
	Ai.CornerSpeed = 9.0;
	Ai.SetPath(Path.Pts, true);
	Cops.Add(Cop);
	AI.Add(Cop, Ai);
	FCopInfo Info;
	Info.PatrolPath = Path.Pts;
	Info.PatrolSpeed = Path.Speed;
	CopInfo.Add(Cop, Info);
}

void AKRGameMode::SpawnChasingCop()
{
	const FVector Pp = Player->PosM();
	const int32 Node = Graph.SpawnNode(Pp, 130.0, 240.0, -Player->GetActorForwardVector());
	const FVector Np = Graph.Nodes[Node];
	FVector Dir = Pp - Np;
	Dir.Z = 0;
	AKRCar* Cop = MakeCar(TEXT("police"), KR::C(Data.PaintPolice), TEXT("police"), Np + FVector(0, 0, 0.6), KR::Rot(KR::Yaw(Dir)));
	Cop->bSirenOn = true;
	FKRAIDriver Ai;
	Ai.Car = Cop;
	Ai.Graph = &Graph;
	Ai.Mode = TEXT("chase");
	Ai.Target = Player;
	Cops.Add(Cop);
	AI.Add(Cop, Ai);
	FCopInfo Info;
	Info.bExtra = true;
	CopInfo.Add(Cop, Info);
}

// ---------------------------------------------------------------------------
// main loop
// ---------------------------------------------------------------------------

void AKRGameMode::ReadInput(double RealDt)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	if (!bViewSet && Cam)
	{
		PC->bAutoManageActiveCameraTarget = false;
		PC->SetViewTarget(Cam);
		PC->SetInputMode(FInputModeGameOnly());
		bViewSet = true;
	}
	auto Down = [PC](const FKey& K) { return PC->IsInputKeyDown(K); };
	auto Hit = [PC](const FKey& K) { return PC->WasInputKeyJustPressed(K); };
	InThrottle = (Down(EKeys::W) || Down(EKeys::Up)) ? 1.0 : 0.0;
	InBrake = (Down(EKeys::S) || Down(EKeys::Down)) ? 1.0 : 0.0;
	InSteer = ((Down(EKeys::D) || Down(EKeys::Right)) ? 1.0 : 0.0) - ((Down(EKeys::A) || Down(EKeys::Left)) ? 1.0 : 0.0);
	bInHandbrake = Down(EKeys::SpaceBar) || Down(EKeys::Gamepad_FaceButton_Bottom);
	bInBoost = Down(EKeys::LeftShift) || Down(EKeys::RightShift) || Down(EKeys::Gamepad_FaceButton_Left) || Down(EKeys::Gamepad_RightShoulder);
	InThrottle = FMath::Max(InThrottle, (double)PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis));
	InBrake = FMath::Max(InBrake, (double)PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis));
	const double Sx = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
	if (FMath::Abs(Sx) > 0.2) InSteer = Sx;
	InSteer = FMath::Clamp(InSteer, -1.0, 1.0);

	if (Hit(EKeys::P) || Hit(EKeys::Escape) || Hit(EKeys::Gamepad_Special_Right))
	{
		bPaused = !bPaused;
		UGameplayStatics::SetGamePaused(this, bPaused);
		Flash(bPaused ? TEXT("PAUSED") : TEXT(""), FLinearColor::White, bPaused ? 99999.0 : 0.0);
	}
	if (bPaused) return;
	if ((Hit(EKeys::C) || Hit(EKeys::Gamepad_FaceButton_Top)) && Cam) Cam->Cycle();
	if (Hit(EKeys::H)) bHelpVisible = !bHelpVisible;
	if (Hit(EKeys::R) || Hit(EKeys::Gamepad_Special_Left)) ResetPlayer();
	if (Hit(EKeys::Enter) || Hit(EKeys::E) || Hit(EKeys::Gamepad_FaceButton_Right)) OnStartPressed();
}

void AKRGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bLoaded || !Player) return;
	const double RealDt = FApp::GetDeltaTime();
	ReadInput(RealDt);
	if (MessageT > 0 && MessageT < 9999.0) MessageT -= RealDt;
	for (FKRPopup& Pop : Popups) Pop.T -= RealDt;
	Popups.RemoveAll([](const FKRPopup& Pop) { return Pop.T <= 0; });
	if (const TObjectPtr<UMaterialInstanceDynamic>* Ev = Mats.Find(TEXT("event")))
		KRWorld::SetEmission(Ev->Get(), EventEmit, 3.0 + 2.0 * FMath::Sin(Clock * 4.0));
	if (bPaused) return;

	const double Dt = FMath::Clamp((double)DeltaSeconds, 1e-4, 1.0 / 30.0);
	Clock += Dt;
	if (Clock > 14.0 && bHelpVisible) bHelpVisible = false;
	PlayerInput(Dt);
	for (AKRCar* C : Cops) if (FKRAIDriver* Ai = AI.Find(C)) Ai->Step(Dt);
	for (AKRCar* C : Rivals) if (FKRAIDriver* Ai = AI.Find(C)) Ai->Step(Dt);
	UpdateSkills(Dt);
	UpdateHazards(Dt);
	switch (Mode)
	{
	case EKRMode::Free: UpdateFree(); break;
	case EKRMode::Countdown: UpdateCountdown(Dt); break;
	case EKRMode::Race: UpdateRace(Dt); break;
	case EKRMode::Results:
		ResultsT -= Dt;
		if (ResultsT <= 0) EndEvent();
		break;
	}
	UpdatePursuit(Dt);
}

void AKRGameMode::PlayerInput(double Dt)
{
	const double Rate = FMath::Abs(InSteer) > FMath::Abs(SteerS) ? 6.0 : 9.0;
	SteerS = FMath::FInterpConstantTo(SteerS, InSteer, Dt, Rate);
	Player->Steer = SteerS;
	Player->Throttle = InThrottle;
	Player->Brake = InBrake;
	Player->bHandbrake = bInHandbrake;
	Player->bBoostInput = bInBoost;
}

// ---------------------------------------------------------------------------
// skills
// ---------------------------------------------------------------------------

void AKRGameMode::Flash(const FString& Text, const FLinearColor& Col, double Time, const FString& Sub)
{
	Message = Text;
	SubMessage = Sub;
	MessageCol = Col;
	MessageT = Time;
}

void AKRGameMode::PushPopup(const FString& Text, double T, const FLinearColor& Col)
{
	FKRPopup Pop;
	Pop.Text = Text;
	Pop.T = T;
	Pop.Col = Col;
	Popups.Insert(Pop, 0);
	if (Popups.Num() > 6) Popups.SetNum(6);
}

void AKRGameMode::AddSkill(const FString& Name, double Pts, const FLinearColor& Col)
{
	ChainPts += Pts;
	ChainCount++;
	ChainMult = FMath::Min(1.0 + ChainCount * 0.25, 5.0);
	ChainTimer = 4.0;
	PushPopup(FString::Printf(TEXT("%s  +%d"), *Name, (int32)Pts), 2.4, Col);
}

void AKRGameMode::BankChain()
{
	if (ChainCount == 0) return;
	const int32 Total = (int32)(ChainPts * ChainMult);
	Score += Total;
	PushPopup(TEXT("BANKED  ") + AKRHud::Fmt(Total), 2.6, FLinearColor(0.5f, 1.f, 0.5f));
	ChainPts = 0; ChainCount = 0; ChainMult = 1;
}

void AKRGameMode::BreakChain(const FString& Reason)
{
	if (ChainCount == 0) return;
	PushPopup(Reason + TEXT(" - CHAIN LOST"), 2.6, FLinearColor(1.f, 0.35f, 0.3f));
	ChainPts = 0; ChainCount = 0; ChainMult = 1;
}

void AKRGameMode::UpdateSkills(double Dt)
{
	const FKRTuning& T = Data.Tuning;
	if (ChainCount > 0)
	{
		if (Player->bDrifting) ChainTimer = FMath::Max(ChainTimer, 1.5);
		ChainTimer -= Dt;
		if (ChainTimer <= 0) BankChain();
	}
	if (Player->bDrifting)
	{
		DriftAcc += FMath::Abs(Player->FwdSpeed) * FMath::Abs(Player->SlipDeg) * Dt * 0.12;
		Player->AddBoost(T.DriftFill * Dt);
	}
	else if (DriftAcc > 0)
	{
		if (DriftAcc > 30.0) AddSkill(TEXT("DRIFT"), DriftAcc);
		DriftAcc = 0;
	}
	if (Player->Kmh() > 200.0)
	{
		SpeedStreak += Dt;
		if (SpeedStreak > 3.0) { SpeedStreak = 0; AddSkill(TEXT("SPEED"), 150); }
	}
	else SpeedStreak = 0;
	if (!Player->bGrounded) Player->AddBoost(T.AirFill * Dt);

	// near misses: pass close to traffic at speed without touching it
	for (auto It = NearCd.CreateIterator(); It; ++It)
	{
		It.Value() -= Dt;
		if (It.Value() <= 0 || !It.Key().IsValid()) It.RemoveCurrent();
	}
	if (Player->Kmh() > 60.0)
	{
		TArray<AKRTrafficCar*> Near;
		Traffic->Nearby(Player->PosM(), 6.0, Near);
		const FTransform Xf = Player->GetActorTransform();
		for (AKRTrafficCar* B : Near)
		{
			if (NearCd.Contains(B) || NearPending.Contains(B)) continue;
			const FVector Local = KR::M(Xf.InverseTransformPosition(KR::CM(B->PosM()))) + Player->Spec.ColliderP;
			const double Rel = (Player->VelM() - B->VelM()).Size();
			if (FMath::Abs(Local.Y) < 3.6 && FMath::Abs(Local.X) < 3.0 && Rel > 14.0) NearPending.Add(B, TPair<double, double>(0.35, Rel));
		}
	}
	for (auto It = NearPending.CreateIterator(); It; ++It)
	{
		It.Value().Key -= Dt;
		if (It.Value().Key > 0) continue;
		AKRTrafficCar* B = It.Key().Get();
		if (B)
		{
			const double* Ht = LastHitT.Find(B);
			const bool bTouched = Ht && Clock - *Ht < 0.6;
			if (!bTouched && !B->bWrecked)
			{
				AddSkill(TEXT("NEAR MISS"), 100 + (int32)It.Value().Value * 2);
				Player->AddBoost(T.NearMissFill);
			}
			NearCd.Add(B, 3.0);
		}
		It.RemoveCurrent();
	}
}

void AKRGameMode::OnLanded(AKRCar* Car, double AirTime)
{
	if (Car != Player) return;
	if (AirTime > 0.7) AddSkill(AirTime > 1.6 ? TEXT("BIG AIR") : TEXT("AIR"), AirTime * 180.0);
}

void AKRGameMode::OnCrash(AKRCar* Car, double Impact)
{
	if (Car == Player)
	{
		if (Cam) Cam->Shake = FMath::Clamp(Impact / 25.0, 0.15, 1.0);
		if (Impact > 15.0 && Clock - LastTakedown > 0.4) BreakChain(TEXT("CRASH"));
	}
	else if (Car->Role == TEXT("police") && Impact > 12.0) DamageCop(Car, Impact * 2.0);
}

void AKRGameMode::OnCarHit(AKRCar* Car, AActor* Other, double Rel)
{
	LastHitT.Add(Other, Clock);
	if (AKRTrafficCar* Tc = Cast<AKRTrafficCar>(Other))
	{
		if (Rel > 12.0 && (Car == Player || Car->Role == TEXT("police")))
			Traffic->Wreck(Tc, Car, Rel, Car->VelM() * 0.45 + FVector(0, 0, 3.0));
		return;
	}
	if (Other->Tags.Contains(TEXT("KRProp")))
	{
		if (Car == Player && Rel > 6.0 && !Smashed.Contains(Other))
		{
			Smashed.Add(Other);
			AddSkill(TEXT("SMASH"), 40);
		}
		return;
	}
	AKRCar* Oc = Cast<AKRCar>(Other);
	if (!Oc || Car != Player) return;
	if (Oc->Role == TEXT("police"))
	{
		DamageCop(Oc, Rel * 2.2);
		if (Heat == 0 && Mode == EKRMode::Free && Rel > 6.0) StartPursuit(TEXT("RAMMED A POLICE CAR"));
	}
	else if (Oc->Role == TEXT("rival") && Rel > 14.0) AddSkill(TEXT("SLAM"), 150);
}

void AKRGameMode::OnTakedown(AKRTrafficCar* Body, AKRCar* By, double Rel)
{
	if (By != Player) return;
	LastTakedown = Clock;
	AddSkill(TEXT("TAKEDOWN"), 250 + Rel * 6.0, FLinearColor(1.f, 0.45f, 0.3f));
	Player->AddBoost(Data.Tuning.TakedownFill);
	if (Cam) Cam->Shake = 0.6;
	if (Heat > 0) Bounty += 300;
}

void AKRGameMode::DamageCop(AKRCar* Cop, double Amount)
{
	if (Cop->bDisabled) return;
	Cop->Damage += Amount;
	if (Cop->Damage > 110.0)
	{
		Cop->bDisabled = true;
		Cop->bSirenOn = false;
		if (FCopInfo* Info = CopInfo.Find(Cop)) Info->DisabledAt = Clock;
		if (Heat > 0)
		{
			Bounty += 2500;
			AddSkill(TEXT("COP TAKEDOWN"), 1000, FLinearColor(0.5f, 0.7f, 1.f));
			Flash(TEXT("COP TAKEDOWN"), FLinearColor(0.5f, 0.7f, 1.f), 1.6);
		}
	}
}

// ---------------------------------------------------------------------------
// free roam: event markers and speed traps
// ---------------------------------------------------------------------------

void AKRGameMode::UpdateFree()
{
	Prompt.Reset();
	const FVector Pp = Player->PosM();
	for (const FKREvent& Ev : Data.Events)
		if (FVector::Dist2D(Ev.Start.P, Pp) < 10.0)
			Prompt = Heat == 0 ? TEXT("ENTER  -  start ") + Ev.Name : TEXT("Lose the police before racing");
	for (const FKRTrap& T : Data.Traps)
	{
		const double Yr = FMath::DegreesToRadians(T.Yaw);
		const FVector F(FMath::Cos(Yr), FMath::Sin(Yr), 0);
		const FVector R(-F.Y, F.X, 0);
		const FVector Rel = Pp - T.P;
		const double Along = FVector::DotProduct(Rel, F), Side = FVector::DotProduct(Rel, R);
		const double* PrevP = TrapPrev.Find(T.Name);
		const double Prev = PrevP ? *PrevP : Along;
		TrapPrev.Add(T.Name, Along);
		if (FMath::Sign(Prev) != FMath::Sign(Along) && FMath::Abs(Side) < T.W * 0.5 + 1.5 && FMath::Abs(Prev - Along) < 10.0)
		{
			const double Kmh = Player->Kmh();
			const double Best = TrapBest.FindRef(T.Name);
			const bool bNew = Kmh > Best;
			if (bNew) TrapBest.Add(T.Name, Kmh);
			Flash(FString::Printf(TEXT("SPEED TRAP  %d KM/H"), (int32)Kmh), FLinearColor(0.4f, 0.8f, 1.f), 2.0,
				T.Name + (bNew ? FString(TEXT("  -  new best")) : FString::Printf(TEXT("  -  best %d"), (int32)Best)));
			AddSkill(TEXT("SPEED TRAP"), Kmh * 2.0, FLinearColor(0.4f, 0.8f, 1.f));
		}
	}
}

void AKRGameMode::OnStartPressed()
{
	if (Mode == EKRMode::Results) { EndEvent(); return; }
	if (Mode != EKRMode::Free || Heat > 0) return;
	for (const FKREvent& Ev : Data.Events)
		if (FVector::Dist2D(Ev.Start.P, Player->PosM()) < 10.0) { StartEvent(Ev); return; }
}

void AKRGameMode::StartEvent(const FKREvent& Ev)
{
	Event = &Ev;
	Mode = EKRMode::Countdown;
	Countdown = 3.5;
	RaceTime = 0;
	Prompt.Reset();
	BankChain();
	Player->Teleport(Ev.Grid[0].P + FVector(0, 0, 0.5), KR::Rot(Ev.Grid[0].Yaw));
	Player->bControlsEnabled = false;
	Player->Boost = 0.5;
	if (Cam) Cam->Snap();
	Racers.Reset();
	FKRRacer Me;
	Me.Car = Player;
	Me.Name = TEXT("YOU");
	Racers.Add(Me);
	const TCHAR* Names[3] = { TEXT("Bheeman"), TEXT("Kuttan"), TEXT("Tintu") };
	const double Lanes[3] = { -2.5, 2.5, 0.0 };
	for (int32 K = 1; K < FMath::Min(4, Ev.Grid.Num()); K++)
	{
		const FLinearColor Col = Data.PaintRival.Num() >= K * 3 ? KR::C(Data.PaintRival, (K - 1) * 3) : FLinearColor::Yellow;
		AKRCar* Rc = MakeCar(TEXT("coupe"), Col, TEXT("rival"), Ev.Grid[K].P + FVector(0, 0, 0.5), KR::Rot(Ev.Grid[K].Yaw));
		Rc->bControlsEnabled = false;
		FKRAIDriver Ai;
		Ai.Car = Rc;
		Ai.Graph = &Graph;
		Ai.LaneOffset = Lanes[K - 1];
		Ai.Cruise = Data.Tuning.MaxSpeed;
		Ai.CornerSpeed = 19.0;
		Ai.SetPath(Ev.Line, Ev.bClosed);
		Ai.Idx = 0;
		Rivals.Add(Rc);
		AI.Add(Rc, Ai);
		FKRRacer R;
		R.Car = Rc;
		R.Name = Names[K - 1];
		Racers.Add(R);
	}
	PlaceGate();
}

void AKRGameMode::UpdateCountdown(double Dt)
{
	Countdown -= Dt;
	if (Countdown > 0) return;
	Mode = EKRMode::Race;
	for (FKRRacer& R : Racers) R.Car->bControlsEnabled = true;
	Flash(TEXT("GO!"), FLinearColor(1.f, 0.75f, 0.3f), 0.8);
}

double AKRGameMode::Progress(const FKRRacer& R) const
{
	const TArray<FKRCheckpoint>& Cps = Event->Checkpoints;
	const int32 N = Cps.Num();
	const FVector Nxt = Cps[FMath::Min(R.Cp, N - 1)].P;
	const FVector Prev = R.Cp > 0 ? Cps[R.Cp - 1].P : Event->Grid[0].P;
	const double Seg = FMath::Max(1.0, FVector::Dist(Prev, Nxt));
	const double D = FVector::Dist(R.Car->PosM(), Nxt);
	return R.Lap * N + R.Cp + (1.0 - FMath::Clamp(D / Seg, 0.0, 1.0)) + (R.bDone ? 1000.0 : 0.0);
}

int32 AKRGameMode::PlayerPosition() const
{
	if (Racers.Num() == 0 || !Event) return 1;
	const FKRRacer& Me = Racers[0];
	const double Mine = Progress(Me);
	int32 Pos = 1;
	for (int32 K = 1; K < Racers.Num(); K++)
	{
		const FKRRacer& R = Racers[K];
		if (R.bDone && !Me.bDone) Pos++;
		else if (R.bDone && Me.bDone && R.Time < Me.Time) Pos++;
		else if (!R.bDone && Progress(R) > Mine) Pos++;
	}
	return Pos;
}

bool AKRGameMode::NextCheckpointPos(FVector& Out) const
{
	if (Racers.Num() == 0 || !Event) return false;
	const TArray<FKRCheckpoint>& Cps = Event->Checkpoints;
	Out = Cps[FMath::Min(Racers[0].Cp, Cps.Num() - 1)].P;
	return true;
}

void AKRGameMode::UpdateRace(double Dt)
{
	RaceTime += Dt;
	const TArray<FKRCheckpoint>& Cps = Event->Checkpoints;
	const double Mine = Progress(Racers[0]);
	for (FKRRacer& R : Racers)
	{
		if (R.bDone) continue;
		AKRCar* Car = R.Car;
		const FKRCheckpoint& Cp = Cps[R.Cp];
		if (FVector::Dist2D(Cp.P, Car->PosM()) < Cp.W * 0.5 + 3.0)
		{
			R.Cp++;
			if (R.Cp >= Cps.Num())
			{
				R.Cp = 0;
				R.Lap++;
				if (Event->Kind != TEXT("circuit") || R.Lap >= Event->Laps)
				{
					R.bDone = true;
					R.Time = RaceTime;
					R.Cp = Cps.Num() - 1;
					if (Car == Player) { FinishRace(); return; }
				}
				else if (Car == Player)
				{
					Flash(R.Lap == Event->Laps - 1 ? FString(TEXT("FINAL LAP")) : FString::Printf(TEXT("LAP %d"), R.Lap + 1), FLinearColor(1.f, 0.75f, 0.3f), 1.5);
				}
			}
			if (Car == Player) PlaceGate();
		}
		if (Car != Player)
		{
			// rubber band so the race stays close
			const double Diff = Mine - Progress(R);
			Car->SpeedMult = FMath::Clamp(1.0 + Diff * 0.05, 0.88, 1.2);
			FKRAIDriver* Ai = AI.Find(Car);
			if (Ai && (Ai->StuckTooLong() || Car->PosM().Z < -1.0))
			{
				Ai->ClearStuck();
				const FKRCheckpoint& Back = Cps[FMath::Max(R.Cp - 1, 0)];
				Car->Teleport(Back.P + FVector(0, 0, 0.6), KR::Rot(Back.Yaw));
			}
		}
	}
}

void AKRGameMode::PlaceGate()
{
	if (!Gate || !Event) return;
	const TArray<FKRCheckpoint>& Cps = Event->Checkpoints;
	const FKRCheckpoint& Cp = Cps[FMath::Min(Racers[0].Cp, Cps.Num() - 1)];
	Gate->SetActorHiddenInGame(false);
	KRWorld::PlaceGate(Gate, Cp.P, Cp.Yaw, Cp.W);
}

void AKRGameMode::FinishRace()
{
	Mode = EKRMode::Results;
	ResultsT = 8.0;
	if (Gate) Gate->SetActorHiddenInGame(true);
	Player->bControlsEnabled = false;
	Results.Reset();
	for (const FKRRacer& R : Racers)
	{
		FKRResultRow Row;
		Row.Name = R.Name;
		Row.Time = R.bDone ? R.Time : 0.0;
		Row.Prog = Progress(R);
		Results.Add(Row);
	}
	Results.Sort([](const FKRResultRow& A, const FKRResultRow& B)
	{
		if (A.Time > 0 && B.Time > 0) return A.Time < B.Time;
		if (A.Time > 0 || B.Time > 0) return A.Time > 0;
		return A.Prog > B.Prog;
	});
	int32 Place = 1;
	for (int32 K = 0; K < Results.Num(); K++) if (Results[K].Name == TEXT("YOU")) Place = K + 1;
	const int32 Rewards[4] = { 5000, 2500, 1000, 250 };
	const TCHAR* Places[4] = { TEXT("1ST"), TEXT("2ND"), TEXT("3RD"), TEXT("4TH") };
	Place = FMath::Clamp(Place, 1, 4);
	Score += Rewards[Place - 1];
	Flash(FString(Places[Place - 1]) + TEXT(" PLACE"), FLinearColor(1.f, 0.8f, 0.3f), 3.0, TEXT("+") + AKRHud::Fmt(Rewards[Place - 1]));
}

void AKRGameMode::EndEvent()
{
	Mode = EKRMode::Free;
	Results.Reset();
	if (Gate) Gate->SetActorHiddenInGame(true);
	Player->bControlsEnabled = true;
	for (AKRCar* Rc : Rivals)
	{
		AI.Remove(Rc);
		Rc->Destroy();
	}
	Rivals.Reset();
	Racers.Reset();
	Event = nullptr;
}

// ---------------------------------------------------------------------------
// police
// ---------------------------------------------------------------------------

void AKRGameMode::StartPursuit(const FString& Reason)
{
	Heat = 1;
	PursuitTime = 0;
	Bounty = 500;
	EscapeMeter = 0;
	BustMeter = 0;
	Flash(TEXT("PURSUIT"), FLinearColor(1.f, 0.3f, 0.25f), 2.5, Reason);
	for (AKRCar* C : Cops)
	{
		if (C->bDisabled) continue;
		if (FKRAIDriver* Ai = AI.Find(C))
		{
			Ai->Mode = TEXT("chase");
			Ai->Target = Player;
		}
		C->bSirenOn = true;
	}
}

void AKRGameMode::UpdatePursuit(double Dt)
{
	const FVector Pp = Player->PosM();
	// clear away knocked-out police cars once nobody is looking
	for (AKRCar* C : TArray<TObjectPtr<AKRCar>>(Cops))
	{
		const FCopInfo* Info = CopInfo.Find(C);
		if (C->bDisabled && Info && Clock - Info->DisabledAt > 6.0 && !Seen(C->PosM())) RemoveCop(C);
	}
	double Nearest = TNumericLimits<double>::Max();
	for (AKRCar* C : Cops) if (!C->bDisabled) Nearest = FMath::Min(Nearest, FVector::Dist(C->PosM(), Pp));
	if (Audio) Audio->SirenLevel = Heat > 0 ? FMath::Clamp(1.0 - Nearest / 160.0, 0.0, 1.0) : 0.0;
	if (Heat == 0)
	{
		if (Mode != EKRMode::Free) return;
		for (AKRCar* C : Cops)
		{
			if (C->bDisabled) continue;
			const double D = FVector::Dist(C->PosM(), Pp);
			if (D < 45.0 && Player->Kmh() > 125.0 && Los(C->PosM(), Pp))
			{
				StartPursuit(FString::Printf(TEXT("SPEEDING  %d KM/H"), (int32)Player->Kmh()));
				return;
			}
		}
		// keep two patrol cars around
		if (Cops.Num() < 2)
			for (const FKRPath& Path : Data.Paths)
				if (Path.Kind == TEXT("patrol") && Cops.Num() < 2) SpawnCopOnPath(Path);
		return;
	}
	PursuitTime += Dt;
	Bounty += Heat * 30.0 * Dt;
	if (Heat < 3 && PursuitTime > Heat * 45.0)
	{
		Heat++;
		Flash(FString::Printf(TEXT("HEAT LEVEL %d"), Heat), FLinearColor(1.f, 0.4f, 0.3f), 1.8);
	}
	int32 Active = 0;
	for (AKRCar* C : Cops) if (!C->bDisabled) Active++;
	if (Active < Heat + 1) SpawnChasingCop();
	bool bSeen = false, bClose = false;
	for (AKRCar* C : Cops)
	{
		if (C->bDisabled) continue;
		const double D = FVector::Dist(C->PosM(), Pp);
		if (D < 75.0 || (D < 170.0 && Los(C->PosM(), Pp))) bSeen = true;
		if (D < 10.0) bClose = true;
		FKRAIDriver* Ai = AI.Find(C);
		if (Ai && (D > 320.0 || Ai->StuckTooLong()) && !Seen(C->PosM()))
		{
			Ai->ClearStuck();
			const int32 Node = Graph.SpawnNode(Pp, 130.0, 220.0, -Player->GetActorForwardVector());
			const FVector Np = Graph.Nodes[Node];
			FVector Dir = Pp - Np;
			Dir.Z = 0;
			C->Teleport(Np + FVector(0, 0, 0.6), KR::Rot(KR::Yaw(Dir)));
		}
	}
	if (bClose && Player->Kmh() < 15.0) BustMeter += Dt / 2.5;
	else BustMeter = FMath::Max(0.0, BustMeter - Dt * 0.8);
	EscapeMeter = FMath::Clamp(EscapeMeter + (!bSeen ? Dt / 9.0 : -Dt * 0.6), 0.0, 1.0);
	if (BustMeter >= 1.0) Busted();
	else if (EscapeMeter >= 1.0) Escaped();
}

void AKRGameMode::Busted()
{
	Flash(TEXT("BUSTED"), FLinearColor(1.f, 0.25f, 0.2f), 3.5, TEXT("Bounty lost"));
	BreakChain(TEXT("BUSTED"));
	EndPursuit();
	Player->Teleport(Data.Spawn.P + FVector(0, 0, 0.6), KR::Rot(Data.Spawn.Yaw));
	if (Cam) Cam->Snap();
}

void AKRGameMode::Escaped()
{
	const int32 B = (int32)Bounty;
	Score += B;
	Flash(TEXT("ESCAPED"), FLinearColor(0.4f, 1.f, 0.5f), 3.0, TEXT("Bounty +") + AKRHud::Fmt(B));
	EndPursuit();
}

void AKRGameMode::EndPursuit()
{
	Heat = 0;
	BustMeter = 0;
	EscapeMeter = 0;
	Bounty = 0;
	for (AKRCar* C : TArray<TObjectPtr<AKRCar>>(Cops))
	{
		const FCopInfo* Info = CopInfo.Find(C);
		if (!Info || Info->bExtra) { RemoveCop(C); continue; }
		C->bSirenOn = false;
		if (FKRAIDriver* Ai = AI.Find(C))
		{
			Ai->Mode = TEXT("path");
			Ai->SetPath(Info->PatrolPath, true);
		}
	}
}

void AKRGameMode::RemoveCop(AKRCar* C)
{
	Cops.Remove(C);
	AI.Remove(C);
	CopInfo.Remove(C);
	C->Destroy();
}

bool AKRGameMode::Los(const FVector& A, const FVector& B) const
{
	FCollisionQueryParams Q(SCENE_QUERY_STAT(KRGameLos), false);
	return !GetWorld()->LineTraceTestByObjectType(KR::CM(A + FVector(0, 0, 1.3)), KR::CM(B + FVector(0, 0, 1.3)), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
}

bool AKRGameMode::Seen(const FVector& P) const
{
	return Cam && !Cam->IsBehind(P) && FVector::Dist(KR::M(Cam->GetActorLocation()), P) < 200.0;
}

// ---------------------------------------------------------------------------
// water, flips, resets
// ---------------------------------------------------------------------------

void AKRGameMode::UpdateHazards(double Dt)
{
	if (Player->PosM().Z < -0.9)
	{
		WaterT += Dt;
		if (WaterT > 0.8)
		{
			WaterT = 0;
			Flash(TEXT("SPLASH!"), FLinearColor(0.4f, 0.8f, 1.f), 1.5);
			BreakChain(TEXT("SPLASH"));
			ResetPlayer();
		}
	}
	else WaterT = 0;
	if (Player->GetActorUpVector().Z < 0.3 && FMath::Abs(Player->FwdSpeed) < 3.0)
	{
		FlipT += Dt;
		if (FlipT > 1.6) { FlipT = 0; ResetPlayer(); }
	}
	else FlipT = 0;
}

void AKRGameMode::ResetPlayer()
{
	if (Mode == EKRMode::Race && Racers.Num() > 0 && Event)
	{
		const FKRRacer& R = Racers[0];
		if (R.Cp > 0)
		{
			const FKRCheckpoint& Back = Event->Checkpoints[R.Cp - 1];
			Player->Teleport(Back.P + FVector(0, 0, 0.6), KR::Rot(Back.Yaw));
		}
		else Player->Teleport(Event->Grid[0].P + FVector(0, 0, 0.6), KR::Rot(Event->Grid[0].Yaw));
	}
	else
	{
		FVector Pos;
		FRotator Rot;
		Graph.RoadPoseNear(Player->PosM(), Pos, Rot);
		Player->Teleport(Pos, Rot);
	}
	if (Cam) Cam->Snap();
}
