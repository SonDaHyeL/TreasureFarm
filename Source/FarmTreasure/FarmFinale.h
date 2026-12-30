#pragma once
#include "CoreMinimal.h"
#include "FarmAnimals.h"
#include "FarmFinale.generated.h"

class AFarmGameMode;
class UPointLightComponent;

/** One of the three thieves in the forest. */
UCLASS()
class AFarmRobber : public AActor
{
	GENERATED_BODY()
public:
	AFarmRobber();
	virtual void Tick(float DeltaTime) override;
	void Init(int32 Index, const FVector& InFire, const FVector& InHouse);
	void Sit();
	void Panic();
	/** Rammed. Returns true when this one has had enough and runs away for good. */
	bool Hit(const FVector& Speed);
	bool CanBeHit() const { return (Mode == EMode::Sitting || Mode == EMode::Panicking) && !Tumble.IsActive(); }
	bool IsBeaten() const { return HitsLeft <= 0; }
	bool IsGone() const { return Mode == EMode::Gone; }
	FTumble Tumble;
	bool bBoss = false;

private:
	enum class EMode : uint8 { Hidden, Sitting, Panicking, Leaving, Gone };
	void Show(bool bOn);
	EMode Mode = EMode::Hidden;
	UPROPERTY() TObjectPtr<USceneComponent> Body;
	UPROPERTY() TObjectPtr<class UFarmPerson> Person;
	FVector Fire = FVector::ZeroVector, House = FVector::ZeroVector, Seat = FVector::ZeroVector, Feet = FVector::ZeroVector, Goal = FVector::ZeroVector;
	int32 HitsLeft = 1;
	float Side = 1.f, Age = 0.f, Stride = 0.f, Left = 0.f, GoalLeft = 0.f, Leap = 0.f;
};

/** The house in the forest: wait for the night, scare the robbers, move in. */
UCLASS()
class AFarmFinale : public AActor
{
	GENERATED_BODY()
public:
	enum class EPhase : uint8 { Locked, Ready, Dusk, Sneak, Hunt, Won, Ending, Title, Done };

	AFarmFinale();
	void Setup(AFarmGameMode* InGame);
	virtual void Tick(float DeltaTime) override;
	bool Interact(AFarmPlayer* Player);
	FString Hint(const AFarmPlayer* Player) const;
	/** What to do next, for the list on the left. */
	FString GoalText() const;
	FString TitleText() const;
	bool LocksInput() const { return Phase == EPhase::Dusk || Phase == EPhase::Ending || Phase == EPhase::Title; }
	bool IsTitle() const { return Phase == EPhase::Title; }
	bool IsWild() const { return Phase == EPhase::Hunt; }
	void RobberHit(AFarmRobber* Robber, const FVector& Speed);
	EPhase GetPhase() const { return Phase; }
	const TArray<TObjectPtr<AFarmRobber>>& GetRobbers() const { return Robbers; }
	FVector GetFire() const { return Fire; }
	float GetNight() const { return Night; }

	static constexpr int32 PranksNeeded = 5;

private:
	void Go(EPhase Next) { Phase = Next; Time = 0.f; }
	void SetNight(float Amount);
	void LookFrom(const FVector& At, const FVector& To, float Blend);
	void LookBack(float Blend);
	void StartHunt();

	UPROPERTY() TObjectPtr<AFarmGameMode> Game;
	UPROPERTY() TArray<TObjectPtr<AFarmRobber>> Robbers;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Flames;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> NightOnly; // Stars, moon, lit windows
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lamps;
	UPROPERTY() TObjectPtr<class ACameraActor> Camera;
	UPROPERTY() TObjectPtr<class UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<class USkyLightComponent> Sky;
	UPROPERTY() TObjectPtr<class UExponentialHeightFogComponent> Fog;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Dome;
	FLinearColor SunColor = FLinearColor::White, FogColor = FLinearColor::White;
	float SunPower = 0.f, SkyPower = 0.f, DomePower = 1.f;
	FVector Fire = FVector::ZeroVector, House = FVector::ZeroVector, Chimney = FVector::ZeroVector;
	EPhase Phase = EPhase::Locked;
	float Time = 0.f, Night = 0.f, NightGoal = 0.f, Puff = 0.f;
};
