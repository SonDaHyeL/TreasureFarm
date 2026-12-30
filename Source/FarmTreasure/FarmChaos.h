#pragma once
#include "CoreMinimal.h"
#include "FarmAnimals.h"
#include "FarmChaos.generated.h"

class AFarmGameMode;
class UPrimitiveComponent;
class UInstancedStaticMeshComponent;
enum class EFarmSound : uint8;

enum class EPrank : uint8 { Pumpkins, Hay, Farmer, Escape, Fence, Scare, Combo, Apples, Miller, Pond, Count };
struct FPrank { const TCHAR* Text; int32 Need; int32 Have = 0; bool IsDone() const { return Have >= Need; } };

/** A piece of fence that is missing. The farmer puts it back. */
struct FFenceGap { TWeakObjectPtr<UInstancedStaticMeshComponent> Many; FTransform At; float Since = 0.f; };

/** Something loose on the farm that rolls, topples or bursts. Takes the place of the same thing on the map. */
UCLASS()
class AFarmProp : public AActor
{
	GENERATED_BODY()
public:
	void TakeOver(class AStaticMeshActor* Original, bool bRound, bool bInBursts, float Mass);
	UPROPERTY() TObjectPtr<UPrimitiveComponent> Body;
	FString Name;
	bool bBursts = false;
	float HitAt = -10.f, LandedAt = -10.f;
	bool bWet = false;

private:
	UFUNCTION() void Bump(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, FVector Impulse, const FHitResult& Hit);
};

/** Pieces that fly around and disappear after a while. */
UCLASS()
class AFarmDebris : public AActor
{
	GENERATED_BODY()
public:
	AFarmDebris();
	void AddPiece(const TCHAR* Shape, const FVector& Offset, const FVector& Size, FLinearColor Color, const FVector& Speed);
};

/** Makes ramming things worth it: everything reacts, and hitting something solid brings the tower down. */
UCLASS()
class AFarmChaos : public AActor
{
	GENERATED_BODY()
public:
	AFarmChaos();
	void Setup(AFarmGameMode* InGame);
	virtual void Tick(float DeltaTime) override;
	/** Everybody in the tower shouts at once. */
	void Shout(AFarmPlayer* Player);
	/** The farmer got hold of the band. */
	void Caught(AFarmPlayer* Player, const FVector& By);
	void Add(int32 Points);
	/** Counts towards a prank on the list. */
	void Did(EPrank Prank, int32 Times = 1);
	void BreakFence(UInstancedStaticMeshComponent* Many, int32 Index, const FVector& Dir, float Speed);
	/** A noise somewhere on the farm: quieter further away, never twice the same. */
	void Noise(EFarmSound Sound, const FVector& At, float Volume = 1.f);
	int32 CountDone() const;
	TArray<FPrank> Pranks;
	TArray<FFenceGap> Gaps;

	int32 Score = 0, Combo = 0;
	float Heat = 0.f; // How wild it is right now, 0 to 1. The music follows it
	float ComboLeft = 0.f;
	int32 Crashes = 0, Broken = 0, Knocked = 0; // Totals, also for the self test

private:
	void Handle(AFarmPlayer* Player, const FHitResult& Hit, const FVector& Dir, float Speed);
	void Crash(AFarmPlayer* Player, const FHitResult& Hit, const FVector& Dir);
	int32 Topple(const FVector& Away);
	/** Time stands still for a blink, which makes a hit feel heavy. */
	void Freeze(float Seconds);
	void LookForSplashes();

	UPROPERTY() TObjectPtr<AFarmGameMode> Game;
	float CrashedAt = -10.f, FastAt = -10.f, NextDust = 0.f, NextLook = 0.f, FallSpeed = 0.f, DingAt = -1.f;
	double FrozenUntil = 0;
	float HeatedAt = -10.f;
	FVector LastSpeed = FVector::ZeroVector, LastAt = FVector::ZeroVector;
};
