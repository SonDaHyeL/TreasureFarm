#pragma once
#include "CoreMinimal.h"
#include "FarmAnimals.h"
#include "FarmChaos.generated.h"

class AFarmGameMode;
class UPrimitiveComponent;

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
	float HitAt = -10.f;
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

	int32 Score = 0, Combo = 0;
	float ComboLeft = 0.f;
	int32 Crashes = 0, Broken = 0, Knocked = 0; // Totals, also for the self test

private:
	void Handle(AFarmPlayer* Player, const FHitResult& Hit, const FVector& Dir, float Speed);
	void Crash(AFarmPlayer* Player, const FHitResult& Hit, const FVector& Dir);
	void Add(int32 Points);

	UPROPERTY() TObjectPtr<AFarmGameMode> Game;
	float CrashedAt = -10.f;
	FVector LastSpeed = FVector::ZeroVector, LastAt = FVector::ZeroVector;
};
