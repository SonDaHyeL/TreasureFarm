#pragma once
#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "UObject/Object.h"
#include <atomic>
#include "FarmMusic.generated.h"

enum class EFarmSound : uint8 { Chime, Talk, Join, Kick, Dig, Crow, Bell, Clap, Thud, Barrel, Crack, Splat, Crash, Ding, Whistle, Caught, Splash, Hammer, Count };

/** Renders the band's tune and all effects from code, so the project needs no audio files. */
class FFarmSynth
{
public:
	static constexpr int32 Rate = 24000, NumStems = 6, Beats = 64;
	static constexpr float BeatSeconds = 60.f / 112.f;

	FFarmSynth();
	void Compose();
	void Mix(TArrayView<int16> Out);

	TArray<float> Stems[NumStems]; // guitar, double bass, drums, violin, trumpet, and the rush that only plays while there is trouble
	TArray<float> Sounds[static_cast<int32>(EFarmSound::Count)];
	std::atomic<float> Target[NumStems];
	std::atomic<bool> bReady{ false };
	std::atomic<int32> Position{ 0 };
	std::atomic<float> Tempo{ 1.f }; // Faster also means higher, like a record on the wrong speed
	struct FVoice { int32 Sound = 0; float Volume = 1, Rate = 1; double At = 0; };
	TQueue<FVoice> Pending;

private:
	float Gain[NumStems] = {}, Pace = 1.f;
	double Exact = 0; // Position with its fraction
	TArray<FVoice> Voices;
};

UCLASS()
class UFarmMusic : public UObject
{
	GENERATED_BODY()
public:
	void Start(UWorld* World);
	void Stop();
	void SetStem(int32 Stem, bool bOn) { Synth->Target[Stem] = bOn ? 1.f : 0.f; }
	/** 0 for a quiet stroll, 1 for complete mayhem. */
	void SetHeat(float Heat);
	/** Rate changes the pitch, so the same hit does not sound the same twice. */
	void Play(EFarmSound Sound, float Volume = 1.f, float Rate = 1.f) { Synth->Pending.Enqueue({ static_cast<int32>(Sound), Volume, Rate }); }
	/** Beats into the tune, for dancing in time. */
	float GetBeat() const { return Synth->Position / (FFarmSynth::Rate * FFarmSynth::BeatSeconds); }

	TSharedPtr<FFarmSynth, ESPMode::ThreadSafe> Synth = MakeShared<FFarmSynth, ESPMode::ThreadSafe>();

private:
	UPROPERTY() TObjectPtr<class USoundWaveProcedural> Wave;
	UPROPERTY() TObjectPtr<class UAudioComponent> Speaker;
};
