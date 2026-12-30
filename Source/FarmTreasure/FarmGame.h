#pragma once
#include "CoreMinimal.h"
#include "FarmAnimals.h"
#include "FarmMusic.h"
#include "FarmStory.h"
#include "GameFramework/GameModeBase.h"
#include "FarmGame.generated.h"

enum class EHide : uint8 { Open, High, Buried, Crate, Tree };

UCLASS()
class AFarmTreasure : public AActor
{
	GENERATED_BODY()
public:
	AFarmTreasure();
	virtual void Tick(float DeltaTime) override;
	void Init(EHide InHide, const FString& InLabel, FLinearColor Color);
	/** Makes this something a neighbour is missing instead of a treasure. */
	void MakeItem(EItem InItem);
	/** Digs up or breaks open the hiding place. */
	void Reveal();

	EHide Hide = EHide::Open;
	EItem Item = EItem::None;
	FString Label;
	bool bRevealed = true;

private:
	UPROPERTY() TObjectPtr<USceneComponent> Gem;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Cover;
	float Age = 0.f, Lift = 0.f;
};

/** Builds the whole farm from code, so the project needs no map of its own. */
UCLASS()
class AFarmWorld : public AActor
{
	GENERATED_BODY()
public:
	AFarmWorld();
	virtual void Tick(float DeltaTime) override;
	void Build();
	void OpenBarn();
	bool bBarnOpen = false;
	int32 PropCount = 0;
	bool bPaintedSky = false, bRealWater = false;

private:
	void Fence(FVector2D From, FVector2D To);
	void Tree(FVector2D At, float Size, const TCHAR* Name);
	bool Prop(const FString& Name, FVector At, float Yaw = 0.f, FVector Scale = FVector::OneVector);
	/** Fills a box with straw bales. */
	void Bales(FVector Center, FVector Size, float Yaw = 0.f);
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> BarnDoor;
	UPROPERTY() TObjectPtr<USceneComponent> Blades;
};

UCLASS()
class AFarmGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AFarmGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	void Toast(const FString& Text);
	void UseAbility(AFarmPlayer* Player);
	void Sound(EFarmSound S) { Music->Play(S); }
	UFarmMusic* GetMusic() const { return Music; }
	const TArray<TObjectPtr<AFarmBuddy>>& GetBuddies() const { return Buddies; }
	int32 BandSize() const;
	bool LocksInput() const { return Story && Story->LocksInput(); }
	void OpenBarn() { Farm->OpenBarn(); }
	int32 CountProps() const { return Farm->PropCount; }
	bool HasSkyAndWater() const { return Farm->bPaintedSky && Farm->bRealWater; }
	bool IsBarnOpen() const { return Farm->bBarnOpen; }
	AFarmTreasure* FindItem(EItem Item) const;
	void AskToQuit();
	void Check(bool bOk, const FString& What);
	void FinishTest();
	/** Hands control to another band member, who may be standing somewhere else. */
	bool SwitchTo(AFarmPlayer* Player, EAnimal Kind);

private:
	AFarmTreasure* AddTreasure(EHide Hide, FVector At, const TCHAR* Label, FLinearColor Color);
	void Collect(AFarmTreasure* T);
	AFarmTreasure* Nearest(const FVector& From, TFunctionRef<bool(const AFarmTreasure*)> Match) const;
	void BuildHud();
	FString Hint() const;
	AFarmTreasure* AbilityTarget(const AFarmPlayer* Player) const;
	AFarmBuddy* BuddyToMeet(const AFarmPlayer* Player) const;
	AFarmBuddy* BuddyInView(const AFarmPlayer* Player) const;
	void LeadBand(AFarmPlayer* Player, float DeltaTime);
	void TickSelfTest(float DeltaTime);

	UPROPERTY() TObjectPtr<AFarmWorld> Farm;
	UPROPERTY() TObjectPtr<AFarmStory> Story;
	UPROPERTY() TObjectPtr<UFarmMusic> Music;
	UPROPERTY() TArray<TObjectPtr<AFarmTreasure>> Treasures;
	UPROPERTY() TArray<TObjectPtr<AFarmBuddy>> Buddies;
	TArray<FVector> Trail; // Where the player has walked, newest last
	TSharedPtr<class SWidget> Hud;
	FString ToastText;
	float ToastLeft = 0.f, QuitAsked = -10.f;
	int32 Total = 0, Found = 0;

	// Self test (-FarmSelfTest)
	FString SelfTest; // "band" or "story"
	int32 Step = 0, Failures = 0;
	float StepTime = 0.f;
	FVector Mark = FVector::ZeroVector;
};
