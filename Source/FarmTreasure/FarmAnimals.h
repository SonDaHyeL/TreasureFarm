#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Components/SceneComponent.h"
#include "FarmAnimals.generated.h"

class UStaticMeshComponent;
class USkeletalMeshComponent;
class UAnimSequence;

UENUM()
enum class EAnimal : uint8 { Donkey, Dog, Cat, Rooster, Cow, Sheep, Duck, Hen };

struct FAnimalSpec
{
	FString Key;            // Name looked up in the asset pack
	FString Label;
	FString Ability;
	float Radius, HalfHeight, Walk, Run, JumpZ;
	FLinearColor Body, Accent;
};
const FAnimalSpec& GetAnimalSpec(EAnimal Kind);

/** Adds a coloured engine shape. Size is in centimetres. */
UStaticMeshComponent* AddShape(AActor* Owner, USceneComponent* Parent, const TCHAR* Shape, FVector Location, FVector Size,
	FLinearColor Color, FRotator Rotation = FRotator::ZeroRotator, bool bCollide = false);

/** Adds one of the pack's props without collision. Returns null when the pack is not installed. */
UStaticMeshComponent* AddProp(AActor* Owner, USceneComponent* Parent, const FString& Name, FVector Location, FRotator Rotation, FVector Scale);

/** Shows the pack's animal when it is in /Game, otherwise a simple stand-in built from shapes. */
UCLASS()
class UAnimalVisual : public USceneComponent
{
	GENERATED_BODY()
public:
	void Setup(EAnimal Kind);
	void Animate(float Speed, float RunSpeed, float DeltaTime);
	bool IsFullyAnimated() const { return Skeletal && Idle && Walk && Run; }

private:
	bool TrySetupPackMesh(const FAnimalSpec& Spec);
	void BuildStandIn(EAnimal Kind, const FAnimalSpec& Spec);

	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Parts;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Legs;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Skeletal;
	UPROPERTY() TObjectPtr<UAnimSequence> Idle;
	UPROPERTY() TObjectPtr<UAnimSequence> Walk;
	UPROPERTY() TObjectPtr<UAnimSequence> Run;
	UPROPERTY() TObjectPtr<UAnimSequence> Playing;
	float Phase = 0.f;
	float Floor = 0.f;
};

UCLASS()
class AFarmPlayer : public ACharacter
{
	GENERATED_BODY()
public:
	AFarmPlayer();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Turns into Kind, standing with its feet at Feet. Fails when there is no room. */
	bool Become(EAnimal Kind, const FVector& Feet);
	bool Become(EAnimal Kind) { return Become(Kind, GetFeet()); }
	FVector GetFeet() const;
	void JumpOrFlap();
	void UseAbility();
	EAnimal GetKind() const { return Current; }

	static constexpr int32 MaxFlaps = 8;

private:
	void ReadInput(float DeltaTime);

	UPROPERTY() TObjectPtr<class USpringArmComponent> Arm;
	UPROPERTY() TObjectPtr<class UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<UAnimalVisual> Visual;
	EAnimal Current = EAnimal::Donkey;
	int32 FlapsLeft = MaxFlaps;
};

/** Friendly animal that strolls around its home spot. */
UCLASS()
class AFarmCritter : public AActor
{
	GENERATED_BODY()
public:
	AFarmCritter();
	virtual void Tick(float DeltaTime) override;
	void Init(EAnimal Kind, float InRoam);
	/** Come over, then stroll back home. */
	void CallTo(const FVector& Spot);

private:
	UPROPERTY() TObjectPtr<UAnimalVisual> Visual;
	FVector Home = FVector::ZeroVector, Goal = FVector::ZeroVector;
	float Roam = 500.f, Wait = 0.f, Speed = 90.f;
};

/** A band member the player is not controlling right now. */
UCLASS()
class AFarmBuddy : public AActor
{
	GENERATED_BODY()
public:
	AFarmBuddy();
	virtual void Tick(float DeltaTime) override;
	void Init(EAnimal InKind, const FVector& Feet);
	void Join();
	/** Walks towards a spot on the player's trail. */
	void FollowTo(const FVector& Spot, float DeltaTime);
	void PlaceAt(const FVector& Feet, const FRotator& Facing);
	FVector GetFeet() const;

	// Little ones are the same animals, only smaller, without the music note.
	float Size = 1.f;
	bool bQuiet = false, bGoingHome = false, bHome = false;

	EAnimal Kind = EAnimal::Dog;
	bool bJoined = false;

private:
	UPROPERTY() TObjectPtr<UAnimalVisual> Visual;
	UPROPERTY() TObjectPtr<USceneComponent> Note;
	float Age = 0.f, Speed = 0.f;
};
