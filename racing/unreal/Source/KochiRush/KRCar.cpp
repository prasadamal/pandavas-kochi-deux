// Kochi Rush (Unreal prototype) - arcade car.
#include "KRCar.h"
#include "KRGameMode.h"
#include "KRWorld.h"
#include "Components/BoxComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"

AKRCar::AKRCar()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	SetRootComponent(Box);
	Box->SetCollisionProfileName(TEXT("PhysicsActor"));
	Box->SetCollisionObjectType(ECC_Vehicle);
	Box->SetHiddenInGame(true);
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
	AutoPossessAI = EAutoPossessAI::Disabled;
}

FVector AKRCar::ToWorldCm(const FVector& CarLocalM) const
{
	return GetActorTransform().TransformPosition(KR::CM(CarLocalM - Spec.ColliderP));
}

FVector AKRCar::PosM() const
{
	return KR::M(ToWorldCm(FVector::ZeroVector));
}

FVector AKRCar::VelM() const
{
	return KR::M(Box->GetPhysicsLinearVelocity());
}

void AKRCar::Setup(AKRGameMode* InGame, const FKRCarSpec& InSpec, const FKRTuning& InT, const FLinearColor& Paint, const FString& InRole)
{
	Game = InGame;
	Spec = InSpec;
	T = InT;
	Role = InRole;
	const FKRData& D = InGame->Data;

	// body collision: the root box sits at the collider centre, everything else is offset from it
	Box->SetBoxExtent(KR::CM(Spec.ColliderS) * 0.5);
	PhysMat = NewObject<UPhysicalMaterial>(this);
	PhysMat->Friction = 0.15f;
	PhysMat->Restitution = 0.05f;
	Box->SetPhysMaterialOverride(PhysMat);
	Box->SetMassOverrideInKg(NAME_None, (float)Spec.Mass, true);
	Box->SetLinearDamping(0.f);
	Box->SetAngularDamping(0.6f);
	Box->SetUseCCD(true);
	Box->SetNotifyRigidBodyCollision(true);
	Box->OnComponentHit.AddDynamic(this, &AKRCar::OnBoxHit);
	Box->SetSimulatePhysics(true);
	Box->SetCenterOfMass(KR::CM(FVector(0, 0, 0.45) - Spec.ColliderP));

	const FVector Off = KR::CM(-Spec.ColliderP);
	KRWorld::FOverrides Ov;
	UMaterialInstanceDynamic* PaintMat = KRWorld::NewMaterial(this, *D.Mat(TEXT("paint")));
	KRWorld::SetColor(PaintMat, Paint);
	Ov.Add(TEXT("paint"), PaintMat);
	if (const FKRMatDef* Tail = D.Mat(TEXT("taillight")))
	{
		TailMat = KRWorld::NewMaterial(this, *Tail);
		TailEmit = KR::C(Tail->Emit);
		Ov.Add(TEXT("taillight"), TailMat);
	}
	if (Role == TEXT("police"))
	{
		const FKRMatDef* R = D.Mat(TEXT("siren_red"));
		const FKRMatDef* B = D.Mat(TEXT("siren_blue"));
		SirenRed = KRWorld::NewMaterial(this, *R, 0.0);
		SirenBlue = KRWorld::NewMaterial(this, *B, 0.0);
		SirenREmit = KR::C(R->Emit);
		SirenBEmit = KR::C(B->Emit);
		Ov.Add(TEXT("siren_red"), SirenRed);
		Ov.Add(TEXT("siren_blue"), SirenBlue);
	}
	UProceduralMeshComponent* BodyMesh = KRWorld::AddMesh(this, Box, Spec.Parts, InGame->Mats, &Ov, TEXT("BodyMesh"));
	BodyMesh->SetRelativeLocation(Off);

	for (const FKRWheel& W : Spec.Wheels)
	{
		USceneComponent* Pivot = KRWorld::AddComponent<USceneComponent>(this, Box);
		Pivot->SetRelativeLocation(KR::CM(W.P) + Off);
		UProceduralMeshComponent* WM = KRWorld::AddMesh(this, Pivot, D.Wheel, InGame->Mats);
		// the wheel mesh is unit radius and unit width across the car
		WM->SetRelativeScale3D(FVector(W.R, W.W, W.R));
		WheelMeshes.Add(WM);
		FWheel Wh;
		Wh.Pivot = Pivot;
		Wh.Mesh = WM;
		Wh.Pos = W.P;
		Wh.R = W.R;
		Wh.bSteer = W.bSteer;
		Wheels.Add(Wh);
	}

	// boost flames: two glowing cones out of the back
	const double RearX = Spec.ColliderP.X - Spec.ColliderS.X * 0.5;
	UMaterialInstanceDynamic* FlameMat = KRWorld::NewMaterial(this, FLinearColor(0.4f, 0.7f, 1.f), 0.5, 0.0, FLinearColor(0.35f, 0.6f, 1.f), 6.0, false);
	for (double S : { -0.45, 0.45 })
	{
		UStaticMeshComponent* F = KRWorld::AddComponent<UStaticMeshComponent>(this, Box);
		F->SetStaticMesh(KRWorld::BasicShape(TEXT("Cone")));
		F->SetMaterial(0, FlameMat);
		F->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		F->SetCastShadow(false);
		F->SetRelativeLocation(KR::CM(FVector(RearX - 0.35, S, 0.36)) + Off);
		F->SetRelativeRotation(FRotator(90, 0, 0));
		F->SetRelativeScale3D(FVector(0.18, 0.18, 0.5));
		F->SetVisibility(false);
		Flames.Add(F);
	}

	// tyre smoke: a small pool of translucent puffs (needs the material from init_unreal.py)
	if (UMaterialInterface* Smoke = KRWorld::TranslucentMaterial())
	{
		for (int32 K = 0; K < 24; K++)
		{
			UStaticMeshComponent* P = KRWorld::AddComponent<UStaticMeshComponent>(this, Box);
			P->SetUsingAbsoluteLocation(true);
			P->SetUsingAbsoluteRotation(true);
			P->SetUsingAbsoluteScale(true);
			P->SetStaticMesh(KRWorld::BasicShape(TEXT("Sphere")));
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Smoke, this);
			M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.85f, 0.85f));
			M->SetScalarParameterValue(TEXT("Opacity"), 0.f);
			P->SetMaterial(0, M);
			P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			P->SetCastShadow(false);
			P->SetVisibility(false);
			Puffs.Add(P);
			PuffMats.Add(M);
			PuffAge.Add(99.0);
		}
	}

	if (Role == TEXT("player"))
	{
		for (const FVector& H : Spec.Head)
		{
			USpotLightComponent* L = NewObject<USpotLightComponent>(this);
			L->SetupAttachment(Box);
			L->SetRelativeLocation(KR::CM(H) + Off);
			L->SetRelativeRotation(FRotator(-4, 0, 0));
			L->SetIntensityUnits(ELightUnits::Candelas);
			L->SetIntensity(220.f);
			L->SetAttenuationRadius(4500.f);
			L->SetInnerConeAngle(16.f);
			L->SetOuterConeAngle(28.f);
			L->SetLightColor(FLinearColor(1.f, 0.95f, 0.85f));
			L->SetCastShadows(false);
			AddInstanceComponent(L);
			L->RegisterComponent();
		}
	}
	AddTickPrerequisiteActor(InGame);
}

void AKRCar::Teleport(const FVector& PosM, const FRotator& Rot)
{
	bPendingTeleport = true;
	TpPos = PosM;
	TpRot = Rot;
	bDrifting = false;
	AirTime = 0;
}

void AKRCar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Dt = FMath::Clamp((double)DeltaSeconds, 1e-4, 1.0 / 30.0);
	Clock += Dt;
	if (bPendingTeleport)
	{
		bPendingTeleport = false;
		const FVector Loc = KR::CM(TpPos) + TpRot.RotateVector(KR::CM(Spec.ColliderP));
		SetActorLocationAndRotation(Loc, TpRot, false, nullptr, ETeleportType::ResetPhysics);
		Box->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Box->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
		PrevVel = FVector::ZeroVector;
	}
	else
	{
		Physics(Dt);
	}
	Visuals(Dt);
}

void AKRCar::Physics(double Dt)
{
	const FVector Up = GetActorUpVector();
	const FVector Fwd = GetActorForwardVector();
	const FVector Right = GetActorRightVector();
	FVector Lv = VelM();
	FVector Av = Box->GetPhysicsAngularVelocityInRadians();

	FVector Dv = Lv - PrevVel;
	Dv.Z = 0;
	if (Dv.Size() > 9.0 && Game.IsValid()) Game->OnCrash(this, Dv.Size());

	// --- suspension ---
	const double Rest = T.SuspensionRest;
	const double Mass = Box->GetMass();
	const double MScale = Mass / T.Mass;
	const double K = T.SpringK * MScale, C = T.DamperC * MScale;
	int32 Contacts = 0;
	FVector NSum = FVector::ZeroVector;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(KRWheel), false, this);
	const FCollisionObjectQueryParams World(ECC_WorldStatic);
	for (FWheel& W : Wheels)
	{
		const FVector Origin = ToWorldCm(W.Pos + FVector(0, 0, Rest));
		const double Length = Rest + W.R;
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Origin, Origin - Up * Length * 100.0, World, Q))
		{
			const double Comp = Length - Hit.Distance * 0.01;
			const FVector Pv = KR::M(Box->GetPhysicsLinearVelocityAtPoint(Hit.ImpactPoint));
			const double CompVel = -FVector::DotProduct(Pv, Up);
			const double Force = FMath::Clamp(K * Comp + C * CompVel, 0.0, Mass * 9.81 * 3.0);
			Box->AddForceAtLocation(Up * Force * 100.0, Hit.ImpactPoint);
			W.Comp = Comp;
			W.bContact = true;
			Contacts++;
			NSum += Hit.ImpactNormal;
		}
		else
		{
			W.Comp = 0;
			W.bContact = false;
		}
	}
	const bool bWasGrounded = bGrounded;
	bGrounded = Contacts >= 2;

	// --- handling ---
	const FVector Gn = Contacts > 0 ? (NSum / Contacts).GetSafeNormal() : FVector::UpVector;
	const FVector F2 = (Fwd - Gn * FVector::DotProduct(Fwd, Gn)).GetSafeNormal();
	const FVector R2 = (Right - Gn * FVector::DotProduct(Right, Gn)).GetSafeNormal();
	const double Vf = FVector::DotProduct(Lv, F2), Vr = FVector::DotProduct(Lv, R2);
	FwdSpeed = Vf;
	const double HSpeed = FMath::Sqrt(Vf * Vf + Vr * Vr);
	SlipDeg = HSpeed > 4.0 ? FMath::RadiansToDegrees(FMath::Atan2(Vr, FMath::Abs(Vf))) : 0.0;

	const bool bOn = bControlsEnabled && !bDisabled;
	const double Thr = bOn ? Throttle : 0.0, Brk = bOn ? Brake : 0.0, St = bOn ? Steer : 0.0;
	const bool bHb = bHandbrake || !bOn;

	bBoosting = bOn && bBoostInput && Boost > 0.01 && Thr > 0.1;
	if (bBoosting) Boost = FMath::Max(0.0, Boost - T.BoostDrain * Dt);
	const double Top = (bBoosting ? T.BoostMaxSpeed : T.MaxSpeed) * SpeedMult;

	UpdateDrift(Dt, St, Vf);

	if (bGrounded)
	{
		double Acc = 0;
		if (Thr > 0 && Vf > -1.0)
		{
			const double Tt = FMath::Clamp(Vf / Top, 0.0, 1.0);
			Acc += Thr * (T.Accel + (bBoosting ? T.BoostAccel : 0.0)) * (1.0 - Tt * Tt);
		}
		else if (Thr > 0) Acc += Thr * T.Brake;
		if (Vf > Top) Acc -= (Vf - Top) * 0.8;
		if (Brk > 0)
		{
			if (Vf > 0.5) Acc -= Brk * T.Brake;
			else Acc -= Brk * 9.0 * (1.0 - FMath::Clamp(-Vf / T.ReverseSpeed, 0.0, 1.0));
		}
		if (Thr == 0 && Brk == 0) Acc -= FMath::Sign(Vf) * FMath::Min(FMath::Abs(Vf) / Dt, T.CoastDecel);
		if (bHb) Acc -= FMath::Sign(Vf) * FMath::Min(FMath::Abs(Vf) / Dt, 5.0);

		double G = T.Grip;
		if (bDrifting) G = T.DriftGrip * (bHandbrake ? 1.0 : 1.8);
		else if (bHb) G *= 0.35;
		const double Kill = FMath::Clamp(G * Dt, 0.0, 1.0);
		const double Dvr = -Vr * Kill;
		double Dvf = Acc * Dt;
		if (bDrifting) Dvf += FMath::Abs(Dvr) * 0.55 * FMath::Sign(Vf);
		Lv += F2 * Dvf + R2 * Dvr;
		Lv -= Lv * (T.DragQuad * Lv.Size() * Dt);
		Box->AddForce(-Gn * T.Downforce * Vf * Vf * MScale * 100.0);

		// steering by yaw rate (Unreal: positive yaw = turn right)
		const double SpeedAbs = FMath::Abs(Vf);
		const double YawMax = FMath::Min(T.YawRateLow, T.LatAccel / FMath::Max(SpeedAbs, 1.0));
		const double Low = FMath::Clamp(SpeedAbs / 5.0, 0.0, 1.0);
		const double Dir = Vf >= -0.5 ? 1.0 : -1.0;
		double Target = St * YawMax * Low * Dir;
		if (bDrifting)
		{
			Target = St * T.DriftYawRate * 0.8 + DriftDir * 0.55;
			const double Over = FMath::Clamp((FMath::Abs(SlipDeg) - 38.0) / 25.0, 0.0, 1.0);
			Target += FMath::Sign(Vr) * Over * 2.6;   // turn into the slide so it never becomes a spin
		}
		const double Cur = FVector::DotProduct(Av, Gn);
		Av += Gn * (Target - Cur) * FMath::Clamp(T.YawResponse * Dt, 0.0, 1.0);
		if (!bWasGrounded && AirTime > 0)
		{
			if (Game.IsValid()) Game->OnLanded(this, AirTime);
			AirTime = 0;
		}
	}
	else
	{
		AirTime += Dt;
		Box->AddForce(FVector::DownVector * T.AirGravity * 100.0, NAME_None, true);
		const FVector Tilt = FVector::CrossProduct(Up, FVector::UpVector);
		Av += Tilt * 2.5 * Dt;
		const FVector YawPart = Up * FVector::DotProduct(Av, Up);
		Av = YawPart + (Av - YawPart) * (1.0 - 1.5 * Dt);
	}
	Box->SetPhysicsLinearVelocity(KR::CM(Lv));
	Box->SetPhysicsAngularVelocityInRadians(Av);
	PrevVel = Lv;
}

void AKRCar::UpdateDrift(double Dt, double St, double Vf)
{
	if (!bGrounded) return;
	if (!bDrifting)
	{
		const bool bByBrake = bHandbrake && FMath::Abs(St) > 0.25 && Vf > 12.0;
		const bool bBySlip = FMath::Abs(SlipDeg) > 22.0 && Vf > 15.0;
		if (bByBrake || bBySlip)
		{
			bDrifting = true;
			DriftTime = 0;
			DriftDir = FMath::Abs(St) > 0.1 ? FMath::Sign(St) : -FMath::Sign(SlipDeg);
		}
	}
	else
	{
		DriftTime += Dt;
		if (DriftTime > 0.35 && !bHandbrake && (FMath::Abs(SlipDeg) < 9.0 || Vf < 7.0)) bDrifting = false;
		else if (Vf < 4.0) bDrifting = false;
	}
}

void AKRCar::Visuals(double Dt)
{
	const double Want = Steer * 30.0 * (1.0 - FMath::Clamp(FMath::Abs(FwdSpeed) / 80.0, 0.0, 0.6));
	VisSteer = FMath::Lerp(VisSteer, Want, 1.0 - FMath::Exp(-12.0 * Dt));
	const double Rest = T.SuspensionRest;
	const FVector Off = KR::CM(-Spec.ColliderP);
	for (FWheel& W : Wheels)
	{
		const double Z = W.bContact ? W.Pos.Z + W.Comp : W.Pos.Z - Rest * 0.3;
		FVector L = W.Pivot->GetRelativeLocation();
		L.Z = FMath::Lerp(L.Z, Z * 100.0 + Off.Z, 1.0 - FMath::Exp(-25.0 * Dt));
		W.Pivot->SetRelativeLocation(L);
		W.Pivot->SetRelativeRotation(FRotator(0, W.bSteer ? VisSteer : 0.0, 0));
		W.Spin += FwdSpeed * Dt / W.R;
		W.Mesh->SetRelativeRotation(FRotator(-FMath::RadiansToDegrees(FMath::Fmod(W.Spin, 2.0 * PI)), 0, 0));
	}
	const bool bBraking = (Brake > 0.1 && FwdSpeed > 1.0) || bHandbrake;
	if (TailMat) KRWorld::SetEmission(TailMat, TailEmit, bBraking ? 5.0 : 1.4);
	for (UStaticMeshComponent* F : Flames)
	{
		F->SetVisibility(bBoosting);
		if (bBoosting) F->SetRelativeScale3D(FVector(0.18, 0.18, 0.5) * (0.8 + 0.4 * FMath::Sin(Clock * 60.0)));
	}
	if (SirenRed)
	{
		const bool bPhase = ((int32)(Clock * 6.0)) % 2 == 0;
		KRWorld::SetEmission(SirenRed, SirenREmit, bSirenOn ? (bPhase ? 9.0 : 0.3) : 0.0);
		KRWorld::SetEmission(SirenBlue, SirenBEmit, bSirenOn ? (bPhase ? 0.3 : 9.0) : 0.0);
	}
	UpdateSmoke(Dt);
}

void AKRCar::UpdateSmoke(double Dt)
{
	if (Puffs.Num() == 0) return;
	const bool bSmoke = bGrounded && FMath::Abs(FwdSpeed) > 5.0 && (bDrifting || bHandbrake);
	PuffTimer -= Dt;
	if (bSmoke && PuffTimer <= 0)
	{
		PuffTimer = 0.045;
		for (const FWheel& W : Wheels)
		{
			if (W.bSteer) continue;
			const int32 K = NextPuff;
			NextPuff = (NextPuff + 1) % Puffs.Num();
			PuffAge[K] = 0;
			Puffs[K]->SetWorldLocation(ToWorldCm(W.Pos + FVector(0, 0, -W.R * 0.4)) + FMath::VRand() * 15.0);
			Puffs[K]->SetVisibility(true);
		}
	}
	for (int32 K = 0; K < Puffs.Num(); K++)
	{
		if (PuffAge[K] > 1.4) continue;
		PuffAge[K] += Dt;
		const double A = PuffAge[K] / 1.4;
		if (A >= 1.0)
		{
			Puffs[K]->SetVisibility(false);
			continue;
		}
		Puffs[K]->AddWorldOffset(FVector(0, 0, 60.0 * Dt));
		Puffs[K]->SetWorldScale3D(FVector(0.6 + 1.8 * A));
		PuffMats[K]->SetScalarParameterValue(TEXT("Opacity"), (float)(0.4 * (1.0 - A)));
	}
}

void AKRCar::OnBoxHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (!OtherActor || !Game.IsValid()) return;
	// hit events repeat while touching; report each actor at most every 0.4 s
	const double* Last = HitCooldown.Find(OtherActor);
	if (Last && Clock - *Last < 0.4) return;
	HitCooldown.Add(OtherActor, Clock);
	FVector OtherVel = FVector::ZeroVector;
	if (OtherComp && OtherComp->IsSimulatingPhysics()) OtherVel = KR::M(OtherComp->GetPhysicsLinearVelocity());
	const double Rel = (PrevVel - OtherVel).Size();
	Game->OnCarHit(this, OtherActor, Rel);
}
