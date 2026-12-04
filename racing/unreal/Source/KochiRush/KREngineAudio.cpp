// Kochi Rush (Unreal prototype) - synthesised engine, squeal, boost and siren.
#include "KREngineAudio.h"
#include "KRCar.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWaveProcedural.h"

static const double Gears[] = { 0.0, 14.0, 27.0, 40.0, 53.0, 66.0, 999.0 };
static constexpr int32 NumGears = UE_ARRAY_COUNT(Gears);

AKREngineAudio::AKREngineAudio()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Audio = CreateDefaultSubobject<UAudioComponent>(TEXT("Audio"));
	SetRootComponent(Audio);
	Audio->bAutoActivate = false;
	Audio->bAllowSpatialization = false;
	Audio->bIsUISound = false;
}

void AKREngineAudio::BeginPlay()
{
	Super::BeginPlay();
	Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(Rate);
	Wave->NumChannels = 1;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Audio->SetSound(Wave);
	Audio->SetVolumeMultiplier(0.6f);
	Audio->Play();
}

void AKREngineAudio::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Car || !Wave) return;
	const double Dt = DeltaSeconds;
	const double Spd = FMath::Abs(Car->FwdSpeed);
	Gear = 1;
	while (Gear < NumGears - 2 && Spd > Gears[Gear]) Gear++;
	const double Lo = Gears[Gear - 1];
	const double Hi = Gear < NumGears - 1 ? Gears[Gear] : 80.0;
	const double Tt = FMath::Clamp((Spd - Lo) / FMath::Max(Hi - Lo, 1.0), 0.0, 1.0);
	double TargetRpm = Car->Throttle > 0.05 || Spd > 2.0 ? 1500.0 + Tt * 5200.0 : 900.0;
	if (!Car->bGrounded && Car->Throttle > 0.1) TargetRpm = 7200.0;
	Rpm = FMath::Lerp(Rpm, TargetRpm, 1.0 - FMath::Exp(-10.0 * Dt));
	const double Load = 0.55 + 0.45 * Car->Throttle;
	const double Squeal = Car->bGrounded && (Car->bDrifting || (Car->bHandbrake && Spd > 8.0)) ? FMath::Clamp(Spd / 30.0, 0.2, 1.0) * 0.32 : 0.0;
	const double Roar = Car->bBoosting ? 0.25 : 0.0;
	SirenT += Dt;
	const double SirenF = FMath::Fmod(SirenT, 1.0) < 0.5 ? 720.0 : 960.0;
	const double Inc = 2.0 * PI * (Rpm / 60.0 * 2.0) / Rate;
	const double SirenInc = 2.0 * PI * SirenF / Rate;

	// keep about 0.1 s of sound queued
	const int32 Wanted = Rate / 10;
	const int32 Queued = Wave->GetAvailableAudioByteCount() / (int32)sizeof(int16);
	const int32 Frames = Wanted - Queued;
	if (Frames <= 0) return;
	Buffer.SetNumUninitialized(Frames);
	for (int32 I = 0; I < Frames; I++)
	{
		Ph = FMath::Fmod(Ph + Inc, 2.0 * PI);
		Ph2 = FMath::Fmod(Ph2 + Inc * 0.5, 2.0 * PI);
		double S = FMath::Sin(Ph) * 0.45 + FMath::Sin(Ph * 2.0) * 0.22 + FMath::Sin(Ph * 3.0) * 0.12 + FMath::Sin(Ph2) * 0.25;
		S = FMath::Clamp(S * 1.6, -1.0, 1.0) * 0.32 * Load;
		const double Nz = Rng.FRand() * 2.0 - 1.0;
		NoiseLp += (Nz - NoiseLp) * 0.08;
		S += NoiseLp * (0.10 + Roar);
		if (Squeal > 0)
		{
			SquealLp += (Nz - SquealLp) * 0.6;
			S += FMath::Sin(Ph * 9.3) * SquealLp * Squeal;
		}
		if (SirenLevel > 0.01)
		{
			SirenPh = FMath::Fmod(SirenPh + SirenInc, 2.0 * PI);
			S += (FMath::Sin(SirenPh) > 0.0 ? 1.0 : -1.0) * 0.08 * SirenLevel;
		}
		Buffer[I] = (int16)FMath::Clamp(S * 32767.0, -32767.0, 32767.0);
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Buffer.GetData()), Frames * (int32)sizeof(int16));
}
