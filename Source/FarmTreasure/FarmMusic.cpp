#include "FarmMusic.h"
#include "Async/Async.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
	float Hz(float Midi) { return 440.f * FMath::Pow(2.f, (Midi - 69.f) / 12.f); }

	/** Adds one note made of harmonics. The tail wraps around so the loop has no seam. */
	void Note(TArray<float>& Out, float Beat, float Length, float Midi, float Volume, TConstArrayView<float> Harmonics,
		float Attack, float Decay, float Vibrato = 0.f)
	{
		constexpr float Dt = 1.f / FFarmSynth::Rate;
		const int32 Start = FMath::RoundToInt(Beat * FFarmSynth::BeatSeconds * FFarmSynth::Rate);
		const float Hold = Length * FFarmSynth::BeatSeconds, Release = .12f;
		const int32 N = FMath::CeilToInt((Hold + Release) * FFarmSynth::Rate);
		float Phase = 0.f;
		for (int32 i = 0; i < N; ++i)
		{
			const float T = i * Dt;
			Phase = FMath::Fmod(Phase + Hz(Midi) * (1.f + Vibrato * FMath::Sin(T * 34.f) * FMath::Min(1.f, T * 4.f)) * Dt, 1.f);
			float V = 0.f;
			for (int32 h = 0; h < Harmonics.Num(); ++h) V += Harmonics[h] * FMath::Sin(2.f * PI * Phase * (h + 1));
			float Env = FMath::Min(1.f, T / Attack) * (Decay > 0.f ? FMath::Exp(-T / Decay) : 1.f);
			if (T > Hold) Env *= 1.f - (T - Hold) / Release;
			Out[(Start + i) % Out.Num()] += V * Env * Volume;
		}
	}

	/** A sound whose pitch slides from one frequency to another, with optional noise. */
	TArray<float> Slide(float Seconds, float From, float To, float Volume, float Decay, float Noise = 0.f, float Buzz = 0.f)
	{
		TArray<float> Out;
		Out.SetNumZeroed(FMath::RoundToInt(Seconds * FFarmSynth::Rate));
		FRandomStream Rand(3);
		float Phase = 0.f, Low = 0.f;
		for (int32 i = 0; i < Out.Num(); ++i)
		{
			const float T = float(i) / FFarmSynth::Rate, A = float(i) / Out.Num();
			Phase = FMath::Fmod(Phase + FMath::Lerp(From, To, A) / FFarmSynth::Rate, 1.f);
			Low += (Rand.FRandRange(-1.f, 1.f) - Low) * .35f;
			const float Tone = FMath::Sin(2 * PI * Phase) + Buzz * (FMath::Sin(4 * PI * Phase) + .7f * FMath::Sin(6 * PI * Phase));
			Out[i] = (Tone * (1.f - Noise) + Low * Noise * 2.f) * Volume * FMath::Exp(-T / Decay) * FMath::Min(1.f, T * 200.f) * FMath::Min(1.f, (1.f - A) * 12.f);
		}
		return Out;
	}

	void Append(TArray<float>& Out, const TArray<float>& Add, float AtSeconds)
	{
		const int32 Start = FMath::RoundToInt(AtSeconds * FFarmSynth::Rate);
		if (Out.Num() < Start + Add.Num()) Out.SetNumZeroed(Start + Add.Num());
		for (int32 i = 0; i < Add.Num(); ++i) Out[Start + i] += Add[i];
	}
}

FFarmSynth::FFarmSynth()
{
	for (int32 i = 0; i < NumStems; ++i) Target[i] = i < 2 ? 1.f : 0.f; // The donkey brings the double bass
}

void FFarmSynth::Compose()
{
	const int32 Length = FMath::RoundToInt(Beats * BeatSeconds * Rate);
	for (TArray<float>& S : Stems) S.SetNumZeroed(Length);

	enum { C, F, G, Am };
	const int32 Song[16] = { C, C, F, C, Am, F, G, G, C, C, F, C, F, G, C, C };
	const int32 Root[] = { 48, 41, 43, 45 };
	const int32 Chord[][3] = { { 60, 64, 67 }, { 60, 65, 69 }, { 59, 62, 67 }, { 60, 64, 69 } };
	const float Pluck[] = { 1.f, .45f, .22f, .1f }, Wood[] = { 1.f, .5f, .15f };
	const float Bow[] = { 1.f, .55f, .4f, .25f, .16f }, Brass[] = { .8f, 1.f, .75f, .5f, .3f, .18f };

	for (int32 Bar = 0; Bar < 16; ++Bar)
	{
		const int32* K = Chord[Song[Bar]];
		const float B = Bar * 4;
		const int32 Pattern[] = { 0, 2, 1, 2, 0, 2, 1, 2 };
		for (int32 i = 0; i < 8; ++i) Note(Stems[0], B + i * .5f, .9f, K[Pattern[i]], i % 4 ? .075f : .1f, Pluck, .004f, .32f);
		for (int32 i = 0; i < 4; ++i) Note(Stems[1], B + i, .8f, Root[Song[Bar]] + (i % 2 ? 7 : 0) - (i == 3 ? 7 : 0), .2f, Wood, .008f, .4f);
		Note(Stems[3], B, 3.8f, K[Bar % 2 ? 1 : 2] + 12, .045f, Bow, .12f, 0.f, .006f);
		Note(Stems[3], B, 1.9f, K[1], .04f, Bow, .12f, 0.f, .006f);
		Note(Stems[3], B + 2, 1.8f, K[2], .04f, Bow, .1f, 0.f, .006f);
		for (int32 i = 0; i < 8; ++i)
		{
			const TArray<float> Hit = i % 4 == 0 ? Slide(.22f, 130, 45, .42f, .09f) : i % 4 == 2 ? Slide(.14f, 240, 180, .24f, .05f, .8f) : Slide(.05f, 900, 900, .07f, .02f, 1.f);
			const int32 Start = FMath::RoundToInt((B + i * .5f) * BeatSeconds * Rate);
			for (int32 s = 0; s < Hit.Num(); ++s) Stems[2][(Start + s) % Length] += Hit[s];
		}
	}

	struct FTone { float Midi, Length; };
	const FTone Tune[] = {
		{76,1},{79,1},{76,.5f},{74,.5f},{72,1},   {74,.5f},{76,.5f},{79,1},{84,2},   {81,1},{84,.5f},{81,.5f},{79,1},{77,1},   {76,1},{79,1},{76,2},
		{81,1},{76,.5f},{81,.5f},{84,1},{83,1},   {81,1.5f},{79,.5f},{77,1},{81,1},   {79,1},{74,1},{79,.5f},{81,.5f},{83,1},   {86,2},{0,2},
		{76,1},{79,1},{76,.5f},{74,.5f},{72,1},   {74,.5f},{76,.5f},{79,1},{84,2},   {81,1},{84,.5f},{81,.5f},{79,1},{77,1},   {76,1},{79,1},{84,2},
		{81,.5f},{81,.5f},{84,1},{81,1},{77,1},   {83,.5f},{83,.5f},{86,1},{83,1},{79,1},   {84,1},{79,1},{76,1},{74,1},   {72,3},{0,1} };
	float At = 0.f;
	for (const FTone& T : Tune)
	{
		if (T.Midi > 0) Note(Stems[4], At, T.Length * .82f, T.Midi - 5 - 7, .075f, Brass, .025f, 1.6f, .003f);
		At += T.Length;
	}
	check(FMath::IsNearlyEqual(At, float(Beats)));

	auto Sound = [this](EFarmSound S) -> TArray<float>& { return Sounds[static_cast<int32>(S)]; };
	for (int32 i = 0; i < 4; ++i) Append(Sound(EFarmSound::Chime), Slide(.5f, Hz(84 + i * 4), Hz(84 + i * 4), .16f, .14f), i * .07f);
	Sound(EFarmSound::Talk) = Slide(.07f, 420, 520, .12f, .05f);
	const int32 Fanfare[] = { 72, 76, 79, 84 };
	for (int32 i = 0; i < 4; ++i) Append(Sound(EFarmSound::Join), Slide(i == 3 ? .7f : .18f, Hz(Fanfare[i]), Hz(Fanfare[i]), .14f, .3f, 0.f, .5f), i * .13f);
	Sound(EFarmSound::Kick) = Slide(.3f, 160, 50, .5f, .09f, .5f);
	for (int32 i = 0; i < 3; ++i) Append(Sound(EFarmSound::Dig), Slide(.16f, 200, 120, .4f, .06f, .95f), i * .15f);
	Append(Sound(EFarmSound::Crow), Slide(.16f, 520, 640, .13f, .4f, 0.f, .8f), 0.f);
	Append(Sound(EFarmSound::Crow), Slide(.14f, 640, 700, .13f, .4f, 0.f, .8f), .2f);
	Append(Sound(EFarmSound::Crow), Slide(.75f, 900, 560, .15f, .6f, 0.f, .8f), .38f);
	for (float P : { 392.f, 784.f, 1177.f, 1650.f }) Append(Sound(EFarmSound::Bell), Slide(2.4f, P, P, 60.f / P, .8f), 0.f);
	FRandomStream Rand(5);
	for (int32 i = 0; i < 90; ++i) Append(Sound(EFarmSound::Clap), Slide(.04f, 900, 700, Rand.FRandRange(.05f, .16f), .015f, 1.f), Rand.FRandRange(0.f, 2.6f));
	bReady = true;
}

void FFarmSynth::Mix(TArrayView<int16> Out)
{
	if (!bReady) { FMemory::Memzero(Out.GetData(), Out.Num() * sizeof(int16)); return; }
	int32 Next;
	while (Pending.Dequeue(Next)) Voices.Emplace(Next, 0);
	int32 P = Position;
	for (int16& Sample : Out)
	{
		float V = 0.f;
		for (int32 s = 0; s < NumStems; ++s)
		{
			Gain[s] += (Target[s] - Gain[s]) * .00006f; // Fades over about a second
			V += Stems[s][P] * Gain[s];
		}
		P = (P + 1) % Stems[0].Num();
		for (TPair<int32, int32>& Voice : Voices) if (Voice.Value < Sounds[Voice.Key].Num()) V += Sounds[Voice.Key][Voice.Value++];
		Sample = static_cast<int16>(FMath::Tanh(V * 1.1f) * 32000.f);
	}
	Position = P;
	Voices.RemoveAll([this](const TPair<int32, int32>& Voice) { return Voice.Value >= Sounds[Voice.Key].Num(); });
}

void UFarmMusic::Start(UWorld* World)
{
	// A thread of its own: the pool can be busy for half a minute preparing a changed map
	Async(EAsyncExecution::Thread, [S = Synth] { S->Compose(); });
	Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(FFarmSynth::Rate);
	Wave->NumChannels = 1;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->SoundGroup = SOUNDGROUP_Music;
	Wave->bLooping = false;
	Wave->OnSoundWaveProceduralUnderflow = FOnSoundWaveProceduralUnderflow::CreateLambda([S = Synth](USoundWaveProcedural* W, int32 Needed)
	{
		TArray<int16> Buffer;
		Buffer.SetNumUninitialized(FMath::Max(Needed, 1024));
		S->Mix(Buffer);
		W->QueueAudio(reinterpret_cast<const uint8*>(Buffer.GetData()), Buffer.Num() * sizeof(int16));
	});
	Speaker = UGameplayStatics::SpawnSound2D(World, Wave, .8f, 1.f, 0.f, nullptr, false, false);
}

void UFarmMusic::Stop()
{
	if (Speaker) Speaker->Stop();
}
