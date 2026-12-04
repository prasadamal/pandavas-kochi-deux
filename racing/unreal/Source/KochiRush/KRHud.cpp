// Kochi Rush (Unreal prototype) - HUD.
#include "KRHud.h"
#include "KRCar.h"
#include "KREngineAudio.h"
#include "KRGameMode.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "RenderUtils.h"

FString AKRHud::Fmt(int32 N)
{
	FString S = FString::FromInt(FMath::Abs(N));
	FString Out;
	while (S.Len() > 3)
	{
		Out = TEXT(",") + S.Right(3) + Out;
		S = S.LeftChop(3);
	}
	return (N < 0 ? TEXT("-") : TEXT("")) + S + Out;
}

static FString FmtTime(double T)
{
	return FString::Printf(TEXT("%d:%05.2f"), (int32)(T / 60.0), FMath::Fmod(T, 60.0));
}

void AKRHud::Text(const FVector2D& Baseline, const FString& S, double Size, const FLinearColor& Col, bool bCenter, double Width)
{
	if (!Font || S.IsEmpty()) return;
	const double Scale = Size / FMath::Max(1.0, (double)Font->GetMaxCharHeight()) * 1.15;
	FVector2D Pos(Baseline.X + (bCenter ? Width * 0.5 : 0.0), Baseline.Y - Size * 0.95);
	FCanvasTextItem Item(Pos, FText::FromString(S), Font, Col);
	Item.Scale = FVector2D(Scale, Scale);
	Item.bCentreX = bCenter;
	Item.bOutlined = true;
	Item.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.75f * Col.A);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AKRHud::Box(double X, double Y, double W, double H, const FLinearColor& Col)
{
	FCanvasTileItem Tile(FVector2D(X, Y), FVector2D(W, H), Col);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
}

void AKRHud::Tris(const TArray<FVector2D>& Fan, const FLinearColor& Col)
{
	// Fan[0] is the centre; Fan[1..] go round the shape
	TArray<FCanvasUVTri> List;
	for (int32 K = 1; K + 1 < Fan.Num(); K++)
	{
		FCanvasUVTri T;
		T.V0_Pos = Fan[0];
		T.V1_Pos = Fan[K];
		T.V2_Pos = Fan[K + 1];
		T.V0_Color = T.V1_Color = T.V2_Color = Col;
		List.Add(T);
	}
	FCanvasTriangleItem Item(List, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AKRHud::Circle(const FVector2D& C, double R, const FLinearColor& Col, int32 Segs)
{
	TArray<FVector2D> Fan = { C };
	for (int32 K = 0; K <= Segs; K++)
	{
		const double A = 2.0 * PI * K / Segs;
		Fan.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
	}
	Tris(Fan, Col);
}

void AKRHud::Star(const FVector2D& C, double R, const FLinearColor& Col)
{
	TArray<FVector2D> Fan = { C };
	for (int32 K = 0; K <= 10; K++)
	{
		const double A = -PI / 2.0 + K * PI / 5.0;
		const double Rr = K % 2 == 0 ? R : R * 0.45;
		Fan.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rr);
	}
	Tris(Fan, Col);
}

void AKRHud::Line(const FVector2D& A, const FVector2D& B, double W, const FLinearColor& Col)
{
	// a thin quad, so it blends like everything else
	const FVector2D D = B - A;
	const double Len = D.Size();
	if (Len < 0.5) return;
	const FVector2D N = FVector2D(-D.Y, D.X) / Len * (W * 0.5);
	TArray<FCanvasUVTri> List;
	FCanvasUVTri T1, T2;
	T1.V0_Pos = A + N; T1.V1_Pos = B + N; T1.V2_Pos = B - N;
	T2.V0_Pos = A + N; T2.V1_Pos = B - N; T2.V2_Pos = A - N;
	T1.V0_Color = T1.V1_Color = T1.V2_Color = Col;
	T2.V0_Color = T2.V1_Color = T2.V2_Color = Col;
	List.Add(T1);
	List.Add(T2);
	FCanvasTriangleItem Item(List, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AKRHud::DrawHUD()
{
	Super::DrawHUD();
	G = GetWorld() ? GetWorld()->GetAuthGameMode<AKRGameMode>() : nullptr;
	if (!G || !G->Player || !Canvas) return;
	if (!Font) Font = GEngine->GetLargeFont();
	const double Dt = FApp::GetDeltaTime();
	if (Dt > 0) Fps = FMath::Lerp(Fps, 1.0 / Dt, 0.05);
	const FVector2D Sz(Canvas->ClipX, Canvas->ClipY);
	if (Sz.Y < 100) return;
	const double Sc = Sz.Y / 900.0;
	AKRCar* Car = G->Player;
	DrawSpeedo(FVector2D(Sz.X - 170 * Sc, Sz.Y - 150 * Sc), Sc, Car);
	DrawChain(Sc, Sz);
	DrawMinimap(FVector2D(Sz.X - 250 * Sc, 24 * Sc), 226 * Sc, Car);
	DrawPursuit(FVector2D(Sz.X - 250 * Sc, 262 * Sc), Sc);
	DrawRace(Sc, Sz);
	DrawMessages(Sc, Sz);
	if (G->bHelpVisible) DrawHelp(Sc);
	Text(FVector2D(12 * Sc, Sz.Y - 10 * Sc), FString::Printf(TEXT("%d FPS   H: help"), FMath::RoundToInt32(Fps)), 13 * Sc, FLinearColor(1, 1, 1, 0.55f));
}

void AKRHud::DrawSpeedo(const FVector2D& C, double Sc, AKRCar* Car)
{
	const double R = 105 * Sc;
	Circle(C, R + 8 * Sc, FLinearColor(0.04f, 0.03f, 0.03f, 0.55f), 40);
	const double A0 = FMath::DegreesToRadians(135.0), A1 = FMath::DegreesToRadians(405.0);
	const double Kmh = Car->Kmh();
	const double T = FMath::Clamp(Kmh / 320.0, 0.0, 1.0);
	const FLinearColor Col = FMath::Lerp(FLinearColor(1.f, 0.55f, 0.15f), FLinearColor(1.f, 0.2f, 0.15f), (float)T);
	const int32 N = 64;
	for (int32 K = 0; K < N; K++)
	{
		const double Fa = (double)K / N, Fb = (double)(K + 1) / N;
		const double Aa = FMath::Lerp(A0, A1, Fa), Ab = FMath::Lerp(A0, A1, Fb);
		const FVector2D Pa = C + FVector2D(FMath::Cos(Aa), FMath::Sin(Aa)) * R;
		const FVector2D Pb = C + FVector2D(FMath::Cos(Ab), FMath::Sin(Ab)) * R;
		Line(Pa, Pb, 8 * Sc, Fb <= T ? Col : FLinearColor(1, 1, 1, 0.18f));
	}
	for (int32 K = 0; K < 9; K++)
	{
		const double A = A0 + (A1 - A0) * K / 8.0;
		const FVector2D D(FMath::Cos(A), FMath::Sin(A));
		Line(C + D * (R - 16 * Sc), C + D * (R - 7 * Sc), 2 * Sc, FLinearColor(1, 1, 1, 0.6f));
	}
	Text(C + FVector2D(-80 * Sc, 12 * Sc), FString::FromInt((int32)Kmh), 52 * Sc, FLinearColor::White, true, 160 * Sc);
	Text(C + FVector2D(-80 * Sc, 36 * Sc), TEXT("KM/H"), 14 * Sc, FLinearColor(1, 1, 1, 0.7f), true, 160 * Sc);
	const FString Gear = Car->FwdSpeed < -1.0 ? FString(TEXT("R")) : FString::FromInt(G->Audio ? G->Audio->Gear : 1);
	Text(C + FVector2D(-80 * Sc, -30 * Sc), Gear, 22 * Sc, FLinearColor(1.f, 0.8f, 0.4f), true, 160 * Sc);
	const double Bw = 190 * Sc;
	const FVector2D Bp = C + FVector2D(-Bw * 0.5, R + 22 * Sc);
	Box(Bp.X, Bp.Y, Bw, 12 * Sc, FLinearColor(0, 0, 0, 0.55f));
	Box(Bp.X, Bp.Y, Bw * Car->Boost, 12 * Sc, Car->bBoosting ? FLinearColor(0.6f, 0.9f, 1.f) : FLinearColor(0.3f, 0.7f, 1.f));
	Text(Bp + FVector2D(0, -4 * Sc), TEXT("BOOST"), 12 * Sc, FLinearColor(0.6f, 0.85f, 1.f));
}

void AKRHud::DrawChain(double Sc, const FVector2D& Sz)
{
	const FVector2D P(24 * Sc, 44 * Sc);
	Text(P, TEXT("SCORE  ") + Fmt(G->Score), 26 * Sc, FLinearColor::White);
	if (G->ChainCount > 0)
	{
		Text(P + FVector2D(0, 38 * Sc), Fmt((int32)G->ChainPts) + FString::Printf(TEXT("  x%.2f"), G->ChainMult), 30 * Sc, FLinearColor(1.f, 0.8f, 0.3f));
		Box(P.X, P.Y + 48 * Sc, 220 * Sc, 5 * Sc, FLinearColor(0, 0, 0, 0.5f));
		Box(P.X, P.Y + 48 * Sc, 220 * Sc * FMath::Clamp(G->ChainTimer / 4.0, 0.0, 1.0), 5 * Sc, FLinearColor(1.f, 0.8f, 0.3f));
	}
	double Y = 92;
	for (const FKRPopup& Pop : G->Popups)
	{
		FLinearColor C = Pop.Col;
		C.A = (float)FMath::Clamp(Pop.T / 0.5, 0.0, 1.0);
		Text(P + FVector2D(0, Y * Sc), Pop.Text, 20 * Sc, C);
		Y += 26;
	}
	if (G->Player->bDrifting && G->DriftAcc > 5.0)
		Text(FVector2D(Sz.X * 0.5 - 150 * Sc, Sz.Y - 130 * Sc), FString::Printf(TEXT("DRIFT  %d"), (int32)G->DriftAcc), 28 * Sc, FLinearColor(1.f, 0.6f, 0.2f), true, 300 * Sc);
}

/** Liang-Barsky segment clipping to a rectangle; false if it is outside. */
static bool Clip(FVector2D& A, FVector2D& B, const FVector2D& Lo, const FVector2D& Hi)
{
	double T0 = 0, T1 = 1;
	const FVector2D D = B - A;
	const double P[4] = { -D.X, D.X, -D.Y, D.Y };
	const double Q[4] = { A.X - Lo.X, Hi.X - A.X, A.Y - Lo.Y, Hi.Y - A.Y };
	for (int32 I = 0; I < 4; I++)
	{
		if (FMath::Abs(P[I]) < 1e-9)
		{
			if (Q[I] < 0) return false;
		}
		else
		{
			const double T = Q[I] / P[I];
			if (P[I] < 0) T0 = FMath::Max(T0, T);
			else T1 = FMath::Min(T1, T);
		}
	}
	if (T0 > T1) return false;
	const FVector2D A0 = A;
	A = A0 + D * T0;
	B = A0 + D * T1;
	return true;
}

void AKRHud::DrawMinimap(const FVector2D& O, double W, AKRCar* Car)
{
	const FVector2D Lo = O, Hi = O + FVector2D(W, W), Centre = O + FVector2D(W, W) * 0.5;
	const FBox2D Rect(Lo, Hi);
	Box(O.X - 4, O.Y - 4, W + 8, W + 8, FLinearColor(0.02f, 0.02f, 0.03f, 0.6f));
	const double Msc = W / 420.0;   // 420 m shown across the map
	// the map works in the file's frame (x east, z south) so that screen y points south
	const FVector Pp = Car->PosM();
	const double Px = Pp.Y, Pz = -Pp.X;
	const FVector F = Car->GetActorForwardVector();
	const double Yaw = FMath::Atan2(F.Y, F.X);   // compass heading
	const double Rot = -Yaw, Cr = FMath::Cos(Rot), Sr = FMath::Sin(Rot);
	auto ToMap = [&](double X, double Z)
	{
		const double Dx = (X - Px) * Msc, Dz = (Z - Pz) * Msc;
		return Centre + FVector2D(Dx * Cr - Dz * Sr, Dx * Sr + Dz * Cr);
	};
	auto FromWorld = [&](const FVector& M) { return ToMap(M.Y, -M.X); };
	const FLinearColor RoadCol(0.75f, 0.75f, 0.8f, 0.8f);
	for (const FKRMinimapLine& L : G->Data.Minimap)
	{
		const double Lw = FMath::Max(2.0, L.W * Msc);
		const int32 N = L.Pts.Num();
		const int32 Segs = L.bClosed ? N : N - 1;
		for (int32 K = 0; K < Segs; K++)
		{
			FVector2D A = ToMap(L.Pts[K].X, L.Pts[K].Y);
			FVector2D B = ToMap(L.Pts[(K + 1) % N].X, L.Pts[(K + 1) % N].Y);
			if (Clip(A, B, Lo, Hi)) Line(A, B, Lw, RoadCol);
		}
	}
	const bool bBlink = ((int32)(GetWorld()->GetRealTimeSeconds() * 4.0)) % 2 == 0;
	for (const FKREvent& Ev : G->Data.Events)
	{
		const FVector2D M = FromWorld(Ev.Start.P);
		if (Rect.IsInside(M)) Circle(M, 6, FLinearColor(1.f, 0.55f, 0.15f));
	}
	for (const FKRTrap& T : G->Data.Traps)
	{
		const FVector2D M = FromWorld(T.P);
		if (Rect.IsInside(M)) Circle(M, 4, FLinearColor(0.3f, 0.7f, 1.f));
	}
	for (AKRCar* Cop : G->Cops)
	{
		const FVector2D M = FromWorld(Cop->PosM());
		if (Rect.IsInside(M))
			Circle(M, 5, G->Heat > 0 ? (bBlink ? FLinearColor(1.f, 0.15f, 0.1f) : FLinearColor(0.2f, 0.4f, 1.f)) : FLinearColor(0.6f, 0.6f, 1.f));
	}
	for (AKRCar* Rv : G->Rivals)
	{
		const FVector2D M = FromWorld(Rv->PosM());
		if (Rect.IsInside(M)) Circle(M, 5, FLinearColor(1.f, 0.85f, 0.1f));
	}
	if (G->Mode == EKRMode::Race || G->Mode == EKRMode::Countdown)
	{
		FVector Cp;
		if (G->NextCheckpointPos(Cp))
		{
			FVector2D A = Centre, B = FromWorld(Cp);
			if (Clip(A, B, Lo, Hi)) Circle(B, 7, FLinearColor(1.f, 0.55f, 0.15f));
		}
	}
	// player arrow (the map turns with the car, so it always points up)
	Tris({ Centre + FVector2D(0, -9), Centre + FVector2D(6, 7), Centre + FVector2D(-6, 7) }, FLinearColor(1.f, 0.25f, 0.15f));
	const FLinearColor Fr(1, 1, 1, 0.35f);
	Box(O.X, O.Y, W, 1.5, Fr);
	Box(O.X, O.Y + W - 1.5, W, 1.5, Fr);
	Box(O.X, O.Y, 1.5, W, Fr);
	Box(O.X + W - 1.5, O.Y, 1.5, W, Fr);
}

void AKRHud::DrawPursuit(const FVector2D& O, double Sc)
{
	if (G->Heat <= 0) return;
	const bool bBlink = ((int32)(GetWorld()->GetRealTimeSeconds() * 3.3)) % 2 == 0;
	Text(O + FVector2D(0, 18 * Sc), TEXT("PURSUIT"), 20 * Sc, bBlink ? FLinearColor(1.f, 0.25f, 0.2f) : FLinearColor(0.35f, 0.55f, 1.f));
	for (int32 K = 0; K < 3; K++)
		Star(O + FVector2D(140 * Sc + K * 28 * Sc, 10 * Sc), 10 * Sc, K < G->Heat ? FLinearColor(1.f, 0.8f, 0.2f) : FLinearColor(1, 1, 1, 0.25f));
	Text(O + FVector2D(0, 44 * Sc), TEXT("BOUNTY  ") + Fmt((int32)G->Bounty), 16 * Sc, FLinearColor::White);
	const double Bw = 226 * Sc;
	Box(O.X, O.Y + 54 * Sc, Bw, 8 * Sc, FLinearColor(0, 0, 0, 0.5f));
	Box(O.X, O.Y + 54 * Sc, Bw * G->EscapeMeter, 8 * Sc, FLinearColor(0.3f, 0.9f, 0.4f));
	Text(O + FVector2D(0, 76 * Sc), TEXT("EVADE"), 12 * Sc, FLinearColor(0.6f, 1.f, 0.6f));
	if (G->BustMeter > 0.01)
	{
		Box(O.X, O.Y + 82 * Sc, Bw, 8 * Sc, FLinearColor(0, 0, 0, 0.5f));
		Box(O.X, O.Y + 82 * Sc, Bw * G->BustMeter, 8 * Sc, FLinearColor(1.f, 0.2f, 0.15f));
		Text(O + FVector2D(0, 104 * Sc), TEXT("BUSTED"), 12 * Sc, FLinearColor(1.f, 0.5f, 0.4f));
	}
}

void AKRHud::DrawRace(double Sc, const FVector2D& Sz)
{
	if (!G->Prompt.IsEmpty())
		Text(FVector2D(Sz.X * 0.5 - 300 * Sc, Sz.Y - 70 * Sc), G->Prompt, 24 * Sc, FLinearColor(1.f, 0.85f, 0.5f), true, 600 * Sc);
	if (G->Mode == EKRMode::Free || !G->Event || G->Racers.Num() == 0) return;
	const FKREvent& Ev = *G->Event;
	const FVector2D P(24 * Sc, Sz.Y - 150 * Sc);
	Box(P.X - 10 * Sc, P.Y - 34 * Sc, 300 * Sc, 140 * Sc, FLinearColor(0, 0, 0, 0.45f));
	Text(P, Ev.Name.ToUpper(), 20 * Sc, FLinearColor(1.f, 0.6f, 0.2f));
	const FKRRacer& Me = G->Racers[0];
	Text(P + FVector2D(0, 40 * Sc), FString::Printf(TEXT("POS  %d / %d"), G->PlayerPosition(), G->Racers.Num()), 30 * Sc, FLinearColor::White);
	if (Ev.Kind == TEXT("circuit"))
		Text(P + FVector2D(0, 72 * Sc), FString::Printf(TEXT("LAP  %d / %d"), FMath::Min(Me.Lap + 1, Ev.Laps), Ev.Laps), 22 * Sc, FLinearColor::White);
	Text(P + FVector2D(0, 98 * Sc), TEXT("TIME  ") + FmtTime(G->RaceTime), 20 * Sc, FLinearColor(1, 1, 1, 0.85f));
	if (G->Mode == EKRMode::Countdown)
	{
		const int32 N = FMath::CeilToInt32(G->Countdown);
		Text(FVector2D(0, Sz.Y * 0.42), N > 0 ? FString::FromInt(N) : FString(TEXT("GO!")), 110 * Sc, FLinearColor(1.f, 0.75f, 0.3f), true, Sz.X);
	}
	if (G->Mode == EKRMode::Results)
	{
		const double Rx = Sz.X * 0.5 - 260 * Sc, Ry = Sz.Y * 0.25, Rw = 520 * Sc, Rh = (60 + 44 * G->Results.Num()) * Sc;
		Box(Rx, Ry, Rw, Rh, FLinearColor(0.05f, 0.03f, 0.02f, 0.82f));
		Text(FVector2D(Rx, Ry + 44 * Sc), TEXT("RESULTS"), 34 * Sc, FLinearColor(1.f, 0.6f, 0.2f), true, Rw);
		double Y = 92;
		for (int32 K = 0; K < G->Results.Num(); K++)
		{
			const FKRResultRow& Row = G->Results[K];
			const FLinearColor Col = Row.Name == TEXT("YOU") ? FLinearColor(1.f, 0.85f, 0.3f) : FLinearColor::White;
			Text(FVector2D(Rx + 40 * Sc, Ry + Y * Sc), FString::Printf(TEXT("%d.  %s"), K + 1, *Row.Name), 24 * Sc, Col);
			Text(FVector2D(Rx + 300 * Sc, Ry + Y * Sc), Row.Time > 0 ? FmtTime(Row.Time) : FString(TEXT("--")), 24 * Sc, Col);
			Y += 44;
		}
	}
}

void AKRHud::DrawMessages(double Sc, const FVector2D& Sz)
{
	if (G->MessageT > 0 && !G->Message.IsEmpty())
	{
		const float A = (float)FMath::Clamp(G->MessageT / 0.4, 0.0, 1.0);
		FLinearColor C = G->MessageCol;
		C.A = A;
		Text(FVector2D(0, Sz.Y * 0.22), G->Message, 54 * Sc, C, true, Sz.X);
		if (!G->SubMessage.IsEmpty())
			Text(FVector2D(0, Sz.Y * 0.22 + 44 * Sc), G->SubMessage, 24 * Sc, FLinearColor(1, 1, 1, A), true, Sz.X);
	}
}

void AKRHud::DrawHelp(double Sc)
{
	static const TCHAR* Lines[] = {
		TEXT("KOCHI RUSH  -  Unreal Engine 5 prototype"),
		TEXT("W / Up  accelerate      S / Down  brake, reverse"),
		TEXT("A D / Left Right  steer      SPACE  handbrake (drift)"),
		TEXT("SHIFT  boost      C  camera      R  reset car"),
		TEXT("ENTER  start an event at an orange marker"),
		TEXT("P  pause      H  hide this help"),
		TEXT("Drift, near-miss traffic, jump and smash for boost."),
		TEXT("Speed past the police to start a pursuit."),
	};
	const int32 N = UE_ARRAY_COUNT(Lines);
	Box(24 * Sc, 210 * Sc, 470 * Sc, (30 + N * 26) * Sc, FLinearColor(0.03f, 0.02f, 0.02f, 0.6f));
	double Y = 34;
	for (int32 K = 0; K < N; K++)
	{
		Text(FVector2D(24 * Sc + 14 * Sc, 210 * Sc + Y * Sc), Lines[K], (K == 0 ? 20 : 15) * Sc, K == 0 ? FLinearColor(1.f, 0.7f, 0.35f) : FLinearColor::White);
		Y += 26;
	}
}
