#pragma once
#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "UObject/Object.h"
#include <atomic>
#include "FarmMusic.generated.h"

enum class EFarmSound : uint8 { Chime, Talk, Join, Kick, Dig, Crow, Bell, Clap, Count };

/** Renders the band's tune and all effects from code, so the project needs no audio files. */
class FFarmSynth
{
public:
	static constexpr int32 Rate = 24000, NumStems = 5, Beats = 64;
	static constexpr float BeatSeconds = 60.f / 112.f;

	FFarmSynth();
	void Compose();
	void Mix(TArrayView<int16> Out);

	TArray<float> Stems[NumStems]; // guitar, double bass, drums, violin, trumpet
	TArray<float> Sounds[static_cast<int32>(EFarmSound::Count)];
	std::atomic<float> Target[NumStems];
	std::atomic<bool> bReady{ false };
	std::atomic<int32> Position{ 0 };
	TQueue<int32> Pending;

private:
	float Gain[NumStems] = {};
	TArray<TPair<int32, int32>> Voices; // sound, next sample
};

UCLASS()
class UFarmMusic : public UObject
{
	GENERATED_BODY()
public:
	void Start(UWorld* World);
	void Stop();
	void SetStem(int32 Stem, bool bOn) { Synth->Target[Stem] = bOn ? 1.f : 0.f; }
	void Play(EFarmSound Sound) { Synth->Pending.Enqueue(static_cast<int32>(Sound)); }
	/** Beats into the tune, for dancing in time. */
	float GetBeat() const { return Synth->Position / (FFarmSynth::Rate * FFarmSynth::BeatSeconds); }

	TSharedPtr<FFarmSynth, ESPMode::ThreadSafe> Synth = MakeShared<FFarmSynth, ESPMode::ThreadSafe>();

private:
	UPROPERTY() TObjectPtr<class USoundWaveProcedural> Wave;
	UPROPERTY() TObjectPtr<class UAudioComponent> Speaker;
};
