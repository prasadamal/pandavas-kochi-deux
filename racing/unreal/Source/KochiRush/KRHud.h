// Kochi Rush (Unreal prototype) - the HUD, drawn on the Canvas: speedometer, boost, skill chain,
// rotating minimap, pursuit meters, race info and messages.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "KRHud.generated.h"

class AKRGameMode;
class AKRCar;
class UFont;

UCLASS()
class AKRHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
	static FString Fmt(int32 N);

private:
	void Text(const FVector2D& Baseline, const FString& S, double Size, const FLinearColor& Col, bool bCenter = false, double Width = 0);
	void Box(double X, double Y, double W, double H, const FLinearColor& Col);
	void Tris(const TArray<FVector2D>& Fan, const FLinearColor& Col);
	void Circle(const FVector2D& C, double R, const FLinearColor& Col, int32 Segs = 18);
	void Star(const FVector2D& C, double R, const FLinearColor& Col);
	void Line(const FVector2D& A, const FVector2D& B, double W, const FLinearColor& Col);

	void DrawSpeedo(const FVector2D& C, double Sc, AKRCar* Car);
	void DrawChain(double Sc, const FVector2D& Sz);
	void DrawMinimap(const FVector2D& O, double W, AKRCar* Car);
	void DrawPursuit(const FVector2D& O, double Sc);
	void DrawRace(double Sc, const FVector2D& Sz);
	void DrawMessages(double Sc, const FVector2D& Sz);
	void DrawHelp(double Sc);

	AKRGameMode* G = nullptr;
	UFont* Font = nullptr;
	double Fps = 60;
};
