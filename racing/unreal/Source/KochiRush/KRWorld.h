// Kochi Rush (Unreal prototype) - turns world.json into actors: procedural meshes, box colliders,
// lights, sky atmosphere, fog, clouds, post processing and water.
#pragma once

#include "CoreMinimal.h"
#include "KRTypes.h"

class AActor;
class UWorld;
class USceneComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UStaticMesh;

namespace KRWorld
{
	using FMatMap = TMap<FString, TObjectPtr<UMaterialInstanceDynamic>>;
	using FOverrides = TMap<FString, UMaterialInterface*>;

	/** Materials made by Content/Python/init_unreal.py; nullptr until the editor has created them. */
	UMaterialInterface* BaseMaterial(bool bTwoSided);
	UMaterialInterface* TranslucentMaterial();

	UMaterialInstanceDynamic* NewMaterial(UObject* Outer, const FLinearColor& Color, double Rough, double Metal,
		const FLinearColor& Emit, double EmitStrength, bool bTwoSided);
	UMaterialInstanceDynamic* NewMaterial(UObject* Outer, const FKRMatDef& Def, double EmitScale = 1.0);
	void SetColor(UMaterialInstanceDynamic* M, const FLinearColor& C);
	void SetEmission(UMaterialInstanceDynamic* M, const FLinearColor& Emit, double Strength);
	void BuildMaterials(UObject* Outer, const FKRData& D, FMatMap& Out);

	/** A procedural mesh with one section per part (file frame converted to Unreal, winding flipped). */
	UProceduralMeshComponent* AddMesh(AActor* Owner, USceneComponent* Parent, const TArray<FKRPart>& Parts,
		const FMatMap& Mats, const FOverrides* Overrides = nullptr, FName Name = NAME_None);

	/** Adds a registered component of type T to an actor, attached to Parent (or as root). */
	template <typename T>
	T* AddComponent(AActor* Owner, USceneComponent* Parent, FName Name = NAME_None);

	AActor* SpawnEmpty(UWorld* World, const FString& Label, const FVector& LocCm = FVector::ZeroVector, const FRotator& Rot = FRotator::ZeroRotator);
	UStaticMesh* BasicShape(const TCHAR* Name);

	void BuildWorld(UWorld* World, const FKRData& D, const FMatMap& Mats);
	void BuildEnvironment(UWorld* World, const FKRData& D);
	AActor* MakeGate(UWorld* World, UMaterialInterface* Mat);
	void PlaceGate(AActor* Gate, const FVector& PosM, double Yaw, double W);
}
