// Kochi Rush (Unreal prototype) - world builder.
#include "KRWorld.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace KRWorld
{
	static const TCHAR* OpaquePath = TEXT("/Game/KochiRush/Materials/M_KR_Opaque.M_KR_Opaque");
	static const TCHAR* TwoSidedPath = TEXT("/Game/KochiRush/Materials/M_KR_TwoSided.M_KR_TwoSided");
	static const TCHAR* TranslucentPath = TEXT("/Game/KochiRush/Materials/M_KR_Translucent.M_KR_Translucent");
	static const TCHAR* FallbackPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

	// Emission is in Godot "energy" units in the file; this maps it to Unreal's brighter scale.
	static constexpr double EmissiveScale = 5.0;

	static bool UsingFallback(UMaterialInterface* M) { return M && M->GetPathName() == FallbackPath; }

	UMaterialInterface* BaseMaterial(bool bTwoSided)
	{
		static TWeakObjectPtr<UMaterialInterface> Cached[2];
		TWeakObjectPtr<UMaterialInterface>& Slot = Cached[bTwoSided ? 1 : 0];
		if (!Slot.IsValid())
		{
			UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, bTwoSided ? TwoSidedPath : OpaquePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!M && bTwoSided) M = LoadObject<UMaterialInterface>(nullptr, OpaquePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!M)
			{
				UE_LOG(LogTemp, Warning, TEXT("Kochi Rush: %s not found, using the engine's basic material. Restart the editor once so Content/Python/init_unreal.py can create it."), OpaquePath);
				M = LoadObject<UMaterialInterface>(nullptr, FallbackPath);
			}
			Slot = M;
		}
		return Slot.Get();
	}

	UMaterialInterface* TranslucentMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cached;
		if (!Cached.IsValid()) Cached = LoadObject<UMaterialInterface>(nullptr, TranslucentPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		return Cached.Get();
	}

	void SetColor(UMaterialInstanceDynamic* M, const FLinearColor& C)
	{
		if (!M) return;
		M->SetVectorParameterValue(TEXT("BaseColor"), C);
		M->SetVectorParameterValue(TEXT("Color"), C);   // engine fallback material
	}

	void SetEmission(UMaterialInstanceDynamic* M, const FLinearColor& Emit, double Strength)
	{
		if (!M) return;
		M->SetVectorParameterValue(TEXT("Emissive"), Emit * (float)(Strength * EmissiveScale));
	}

	UMaterialInstanceDynamic* NewMaterial(UObject* Outer, const FLinearColor& Color, double Rough, double Metal,
		const FLinearColor& Emit, double EmitStrength, bool bTwoSided)
	{
		UMaterialInterface* Base = BaseMaterial(bTwoSided);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Outer);
		SetColor(M, UsingFallback(Base) && EmitStrength > 0.5 ? Emit : Color);
		M->SetScalarParameterValue(TEXT("Roughness"), (float)Rough);
		M->SetScalarParameterValue(TEXT("Metallic"), (float)Metal);
		SetEmission(M, Emit, EmitStrength);
		return M;
	}

	UMaterialInstanceDynamic* NewMaterial(UObject* Outer, const FKRMatDef& Def, double EmitScale)
	{
		const FLinearColor Emit = Def.Emit.Num() >= 3 ? KR::C(Def.Emit) : FLinearColor::Black;
		return NewMaterial(Outer, KR::C(Def.Color), Def.Rough, Def.Metal, Emit, Def.EmitStrength * EmitScale, Def.bTwoSided);
	}

	void BuildMaterials(UObject* Outer, const FKRData& D, FMatMap& Out)
	{
		Out.Reset();
		for (const FKRMatDef& Def : D.Materials)
		{
			const bool bSiren = Def.Id.StartsWith(TEXT("siren"));
			Out.Add(Def.Id, NewMaterial(Outer, Def, bSiren ? 0.0 : 1.0));
		}
		if (UMaterialInstanceDynamic* W = Out.FindRef(TEXT("water")))
		{
			W->SetScalarParameterValue(TEXT("Roughness"), 0.04f);
			W->SetScalarParameterValue(TEXT("Specular"), 0.8f);
		}
	}

	template <typename T>
	T* AddComponent(AActor* Owner, USceneComponent* Parent, FName Name)
	{
		T* C = NewObject<T>(Owner, Name);
		if (USceneComponent* SC = Cast<USceneComponent>(C))
		{
			if (Parent) SC->SetupAttachment(Parent);
			else Owner->SetRootComponent(SC);
		}
		Owner->AddInstanceComponent(C);
		C->RegisterComponent();
		return C;
	}

	template UProceduralMeshComponent* AddComponent<UProceduralMeshComponent>(AActor*, USceneComponent*, FName);
	template UStaticMeshComponent* AddComponent<UStaticMeshComponent>(AActor*, USceneComponent*, FName);
	template UBoxComponent* AddComponent<UBoxComponent>(AActor*, USceneComponent*, FName);
	template USceneComponent* AddComponent<USceneComponent>(AActor*, USceneComponent*, FName);
	template UPointLightComponent* AddComponent<UPointLightComponent>(AActor*, USceneComponent*, FName);

	AActor* SpawnEmpty(UWorld* World, const FString& Label, const FVector& LocCm, const FRotator& Rot)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), LocCm, Rot, P);
		USceneComponent* Root = AddComponent<USceneComponent>(A, nullptr, TEXT("Root"));
		Root->SetWorldLocationAndRotation(LocCm, Rot);
#if WITH_EDITOR
		A->SetActorLabel(Label);
#endif
		return A;
	}

	UStaticMesh* BasicShape(const TCHAR* Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
	}

	UProceduralMeshComponent* AddMesh(AActor* Owner, USceneComponent* Parent, const TArray<FKRPart>& Parts,
		const FMatMap& Mats, const FOverrides* Overrides, FName Name)
	{
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(Owner, Name);
		if (Parent) PM->SetupAttachment(Parent);
		else Owner->SetRootComponent(PM);
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PM->bUseAsyncCooking = true;
		for (int32 S = 0; S < Parts.Num(); S++)
		{
			const FKRPart& Part = Parts[S];
			const int32 N = Part.V.Num() / 3;
			TArray<FVector> Verts;
			Verts.SetNumUninitialized(N);
			for (int32 K = 0; K < N; K++) Verts[K] = KR::CM(KR::V(Part.V, K * 3));
			TArray<FVector> Normals;
			Normals.Init(FVector::ZeroVector, N);
			TArray<int32> Tris;
			Tris.SetNumUninitialized(Part.I.Num());
			for (int32 T = 0; T + 2 < Part.I.Num(); T += 3)
			{
				const int32 A = Part.I[T], B = Part.I[T + 1], C = Part.I[T + 2];
				// The file's triangles are clockwise seen from the front; Unreal wants counter-clockwise.
				// With Unreal's left-handed axes the front normal of (a, b, c) is (b - a) x (c - a).
				const FVector Fn = FVector::CrossProduct(Verts[B] - Verts[A], Verts[C] - Verts[A]);
				Normals[A] += Fn;
				Normals[B] += Fn;
				Normals[C] += Fn;
				Tris[T] = A;
				Tris[T + 1] = C;
				Tris[T + 2] = B;
			}
			for (FVector& Nn : Normals) Nn = Nn.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			PM->CreateMeshSection_LinearColor(S, Verts, Tris, Normals, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
			UMaterialInterface* Mat = nullptr;
			if (Overrides)
				if (UMaterialInterface* const* O = Overrides->Find(Part.Mat)) Mat = *O;
			if (!Mat)
				if (const TObjectPtr<UMaterialInstanceDynamic>* M = Mats.Find(Part.Mat)) Mat = M->Get();
			PM->SetMaterial(S, Mat);
		}
		Owner->AddInstanceComponent(PM);
		PM->RegisterComponent();
		return PM;
	}

	void BuildWorld(UWorld* World, const FKRData& D, const FMatMap& Mats)
	{
		// render meshes, one component per 200 m chunk
		AActor* Meshes = SpawnEmpty(World, TEXT("KR_WorldMeshes"));
		for (const FKRChunk& Ch : D.Chunks)
			AddMesh(Meshes, Meshes->GetRootComponent(), Ch.Parts, Mats, nullptr, FName(*(TEXT("Chunk_") + Ch.Name)));

		// static collision boxes
		AActor* Cols = SpawnEmpty(World, TEXT("KR_WorldColliders"));
		Cols->GetRootComponent()->SetMobility(EComponentMobility::Static);
		int32 Idx = 0;
		for (const FKRCollider& C : D.Colliders)
		{
			UBoxComponent* B = NewObject<UBoxComponent>(Cols, FName(*FString::Printf(TEXT("Box_%d"), Idx++)));
			B->SetupAttachment(Cols->GetRootComponent());
			B->SetMobility(EComponentMobility::Static);
			B->SetBoxExtent(KR::CM(C.S) * 0.5, false);
			B->SetRelativeLocationAndRotation(KR::CM(C.P), KR::Rot(C.Yaw, C.Pitch));
			B->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			B->SetGenerateOverlapEvents(false);
			Cols->AddInstanceComponent(B);
			B->RegisterComponent();
		}

		// street lamps
		AActor* Lamps = SpawnEmpty(World, TEXT("KR_Lamps"));
		for (const FKRLight& L : D.Lights)
		{
			UPointLightComponent* P = NewObject<UPointLightComponent>(Lamps);
			P->SetupAttachment(Lamps->GetRootComponent());
			P->SetMobility(EComponentMobility::Movable);
			P->SetRelativeLocation(KR::CM(L.P));
			P->SetIntensityUnits(ELightUnits::Candelas);
			P->SetIntensity((float)(L.Energy * 60.0));
			P->SetLightColor(L.Color);
			P->SetAttenuationRadius((float)(L.Range * 100.0));
			P->SetSourceRadius(15.f);
			P->SetCastShadows(false);
			Lamps->AddInstanceComponent(P);
			P->RegisterComponent();
		}

		// water: one big glossy plane
		AActor* Water = SpawnEmpty(World, TEXT("KR_Water"));
		UProceduralMeshComponent* WM = NewObject<UProceduralMeshComponent>(Water, TEXT("Water"));
		WM->SetupAttachment(Water->GetRootComponent());
		WM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		const double H = D.WaterSize * 50.0, Z = D.WaterY * 100.0;
		const TArray<FVector> V = { FVector(-H, -H, Z), FVector(H, -H, Z), FVector(H, H, Z), FVector(-H, H, Z) };
		const TArray<int32> T = { 0, 2, 1, 0, 3, 2 };
		const TArray<FVector> N = { FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector };
		WM->CreateMeshSection_LinearColor(0, V, T, N, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (const TObjectPtr<UMaterialInstanceDynamic>* M = Mats.Find(TEXT("water"))) WM->SetMaterial(0, M->Get());
		WM->SetCastShadow(false);
		Water->AddInstanceComponent(WM);
		WM->RegisterComponent();
	}

	void BuildEnvironment(UWorld* World, const FKRData& D)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// sun: heading/elevation in compass degrees; the light points from the sun into the scene
		const double Hd = FMath::DegreesToRadians(D.SunHeading), El = FMath::DegreesToRadians(D.SunElevation);
		const FVector ToSun(FMath::Cos(Hd) * FMath::Cos(El), FMath::Sin(Hd) * FMath::Cos(El), FMath::Sin(El));
		ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0, 0, 10000), (-ToSun).Rotation(), P);
		if (UDirectionalLightComponent* DL = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			DL->SetMobility(EComponentMobility::Movable);
			DL->SetIntensity((float)(10.0 * D.SunEnergy));
			// the atmosphere already tints a low sun orange, so only keep part of the file's colour
			DL->SetLightColor(FLinearColor::LerpUsingHSV(D.SunColor, FLinearColor::White, 0.55f));
			DL->SetAtmosphereSunLight(true);
			DL->SetCastShadows(true);
			DL->DynamicShadowDistanceMovableLight = 40000.f;
			DL->DynamicShadowCascades = 4;
			DL->MarkRenderStateDirty();
		}

		World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, P);

		ASkyLight* Sky = World->SpawnActorDeferred<ASkyLight>(ASkyLight::StaticClass(), FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (USkyLightComponent* SL = Sky->GetLightComponent())
		{
			SL->SetMobility(EComponentMobility::Movable);
			SL->bRealTimeCapture = true;
			SL->Intensity = 1.2f;
			SL->bLowerHemisphereIsBlack = false;
			SL->LowerHemisphereColor = D.SkyGround;
		}
		Sky->FinishSpawning(FTransform::Identity);

		AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FVector(0, 0, -200), FRotator::ZeroRotator, P);
		if (UExponentialHeightFogComponent* F = Fog->GetComponent())
		{
			F->SetFogDensity(0.012f);
			F->SetFogHeightFalloff(0.08f);
			F->SetFogInscatteringColor(D.SkyFog * 0.35f);
			F->SetStartDistance(3000.f);
		}

		World->SpawnActor<AVolumetricCloud>(AVolumetricCloud::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, P);

		APostProcessVolume* PP = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, P);
		PP->bUnbound = true;
		FPostProcessSettings& S = PP->Settings;
		S.bOverride_AutoExposureBias = true;
		S.AutoExposureBias = 0.6f;
		S.bOverride_BloomIntensity = true;
		S.BloomIntensity = 0.9f;
		S.bOverride_VignetteIntensity = true;
		S.VignetteIntensity = 0.35f;
		S.bOverride_ColorSaturation = true;
		S.ColorSaturation = FVector4(1.12, 1.12, 1.12, 1.0);
		S.bOverride_ColorContrast = true;
		S.ColorContrast = FVector4(1.06, 1.06, 1.06, 1.0);
		S.bOverride_MotionBlurAmount = true;
		S.MotionBlurAmount = 0.25f;
		S.bOverride_LensFlareIntensity = true;
		S.LensFlareIntensity = 0.f;
	}

	AActor* MakeGate(UWorld* World, UMaterialInterface* Mat)
	{
		AActor* G = SpawnEmpty(World, TEXT("KR_Gate"));
		UStaticMesh* Cyl = BasicShape(TEXT("Cylinder"));
		UStaticMesh* Cube = BasicShape(TEXT("Cube"));
		const TCHAR* Names[3] = { TEXT("PostL"), TEXT("PostR"), TEXT("Bar") };
		for (int32 K = 0; K < 3; K++)
		{
			UStaticMeshComponent* SM = NewObject<UStaticMeshComponent>(G, Names[K]);
			SM->SetupAttachment(G->GetRootComponent());
			SM->SetStaticMesh(K < 2 ? Cyl : Cube);
			SM->SetMaterial(0, Mat);
			SM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			SM->SetCastShadow(false);
			G->AddInstanceComponent(SM);
			SM->RegisterComponent();
		}
		G->SetActorHiddenInGame(true);
		return G;
	}

	void PlaceGate(AActor* Gate, const FVector& PosM, double Yaw, double W)
	{
		Gate->SetActorLocationAndRotation(KR::CM(PosM), KR::Rot(Yaw));
		TArray<UStaticMeshComponent*> Parts;
		Gate->GetComponents(Parts);
		for (UStaticMeshComponent* SM : Parts)
		{
			const FString N = SM->GetName();
			if (N == TEXT("Bar"))
			{
				// basic shapes are 1 m; the bar runs across the road (local Y)
				SM->SetRelativeLocation(FVector(0, 0, 700));
				SM->SetRelativeScale3D(FVector(0.5, W, 0.5));
			}
			else
			{
				const double Side = N == TEXT("PostL") ? -1.0 : 1.0;
				SM->SetRelativeLocation(FVector(0, Side * W * 50.0, 350));
				SM->SetRelativeScale3D(FVector(0.5, 0.5, 7.0));
			}
		}
	}
}
