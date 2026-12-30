#pragma once
#include "CoreMinimal.h"
#include "FarmAnimals.h"
#include "FarmStory.generated.h"

class AFarmGameMode;

enum class EQuest : uint8 { Farmer, Miller, Sheep, Cow, Duck, Count };
enum class EItem : uint8 { None, Key, Hat, Bell, Count };
enum class EAsk : uint8 { New, Asked, Done };

struct FSpeech { FString Who, Text; };

/** Someone on the farm with a favour to ask. */
UCLASS()
class AFarmNeighbor : public AActor
{
	GENERATED_BODY()
public:
	AFarmNeighbor();
	virtual void Tick(float DeltaTime) override;
	void Init(EQuest InQuest, const FVector& Feet, float Yaw);
	void PlaceAt(const FVector& Feet, float Yaw);
	void PutOnHat();

	EQuest Quest = EQuest::Farmer;
	FVector HomeFeet = FVector::ZeroVector;
	float HomeYaw = 0.f;
	bool bWantsToTalk = true;
	float Hop = 0.f;
	/** Bowled over by the band; grumbles after getting up. */
	void Knock(const FVector& Speed);
	void Startle() { Jump = Rest = 1.f; }
	bool IsHuman() const { return Quest == EQuest::Farmer || Quest == EQuest::Miller; }
	/** The farmer runs after whoever makes too much trouble. */
	void Chase(const FString& Shout);
	/** Something was broken; after a few times within sight the farmer has had enough. */
	void Witness(const FVector& At);
	bool IsChasing() const { return bChasing; }
	/** Forgets the chase and gets up, ready for a concert. */
	void CalmDown();
	FTumble Tumble;

private:
	float Middle() const { return IsHuman() ? 88.f : GetAnimalSpec(Quest == EQuest::Sheep ? EAnimal::Sheep : Quest == EQuest::Cow ? EAnimal::Cow : EAnimal::Duck).HalfHeight; }
	/** Steps towards a place, around walls and over fences. False when there is no way. */
	bool StepTo(const FVector& Goal, float Speed, float DeltaTime);
	void Work(AFarmGameMode* Game, float DeltaTime);
	UPROPERTY() TObjectPtr<class UFarmPerson> Person;
	UPROPERTY() TObjectPtr<USceneComponent> Fury;
	bool bChasing = false;
	int32 Seen = 0;
	float ChaseTime = 0.f, Rest = 0.f, Patience = 0.f, SeenLeft = 0.f, Stuck = 0.f, Vault = 0.f, Side = 1.f, Moving = 0.f, Stride = 0.f, Hammering = 0.f;
	UPROPERTY() TObjectPtr<USceneComponent> Body;
	UPROPERTY() TObjectPtr<USceneComponent> Bubble;
	UPROPERTY() TObjectPtr<UAnimalVisual> Visual;
	FVector Feet = FVector::ZeroVector;
	float Age = 0.f, Jump = 0.f;
};

/** Favours, conversations, the animal tower and the concert. */
UCLASS()
class AFarmStory : public AActor
{
	GENERATED_BODY()
public:
	AFarmStory();
	void Setup(AFarmGameMode* InGame);
	virtual void Tick(float DeltaTime) override;

	/** What E does right now. Returns false when the story has no use for it. */
	bool Interact(AFarmPlayer* Player);
	FString Hint(const AFarmPlayer* Player) const;
	void Say(TArray<FSpeech> Lines, TFunction<void()> Done = nullptr);
	void Recruited(EAnimal Kind);
	void GotItem(EItem Item);

	bool IsTalking() const { return !Speech.IsEmpty(); }
	const FSpeech& CurrentLine() const { return Speech[0]; }
	bool InConcert() const { return bConcert; }
	bool LocksInput() const { return IsTalking() || bConcert; }
	int32 Helped() const;
	AFarmNeighbor* GetNeighbor(EQuest Quest) const { return Neighbors[static_cast<int32>(Quest)]; }
	TArray<AFarmBuddy*> FollowingKids() const;

	void TickTest(float DeltaTime);

private:
	void Talk(AFarmNeighbor* Who);
	bool Fulfilled(EQuest Quest) const;
	AFarmNeighbor* NeighborNear(const AFarmPlayer* Player) const;
	AFarmBuddy* KidNear(const AFarmPlayer* Player) const;
	bool NearBell(const AFarmPlayer* Player) const;
	void StackUp(AFarmPlayer* Player);
	void BeginConcert(AFarmPlayer* Player);
	void EndConcert();
	EAsk& State(EQuest Q) { return States[static_cast<int32>(Q)]; }
	bool Has(EItem I) const { return Items[static_cast<int32>(I)]; }

	UPROPERTY() TObjectPtr<AFarmGameMode> Game;
	UPROPERTY() TArray<TObjectPtr<AFarmNeighbor>> Neighbors;
	UPROPERTY() TArray<TObjectPtr<AFarmBuddy>> Lambs;
	UPROPERTY() TArray<TObjectPtr<AFarmBuddy>> Ducklings;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Confetti;
	UPROPERTY() TObjectPtr<class ACameraActor> ConcertCamera;
	UPROPERTY() TObjectPtr<USceneComponent> BellRoot;

	TArray<FSpeech> Speech;
	TFunction<void()> OnSpeechDone;
	EAsk States[static_cast<int32>(EQuest::Count)] = {};
	bool Items[static_cast<int32>(EItem::Count)] = {};
	bool bConcert = false;
	int32 ConcertsPlayed = 0;
	float ConcertTime = 0.f, BellSwing = 0.f;
	FVector BeforeConcert = FVector::ZeroVector;

	int32 Step = 0, Sub = 0;
	uint64 TestFrame = 0;
	double TestClock = 0;
	float StepTime = 0.f;
};
