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

/** The spot on the land below or above At; At.Z is ignored. Things that float stay on the pond instead of its bed. */
FVector OnGround(const UWorld* World, FVector At, bool bFloats = false);

/** One step for somebody on two legs, around walls and through fences. False when there is no way. */
bool StepAround(AActor* Who, FVector& Feet, float& Side, const FVector& Goal, float Speed, float DeltaTime, bool& bFence);

/** Lets an animal be heard from where it stands. */
void Call(UWorld* World, EAnimal Kind, const FVector& At, float Volume = 1.f, float Pitch = 1.f);

/** Adds one of the pack's props without collision. Returns null when the pack is not installed. */
UStaticMeshComponent* AddProp(AActor* Owner, USceneComponent* Parent, const FString& Name, FVector Location, FRotator Rotation, FVector Scale);

/** Being knocked head over heels: flies, bounces, lies dazed, gets up. */
struct FTumble
{
	bool IsActive() const { return bAir || Down > 0; }
	void Start(const FVector& InSpeed);
	/** Moves the actor. Half is how high its centre is above its feet, Flat how high when lying down. Returns true at the moment it is back on its feet. */
	bool Tick(AActor* Who, float Half, float Flat, float DeltaTime, bool bFloats = false);

private:
	FVector Speed = FVector::ZeroVector;
	float Spin = 0.f, Down = 0.f;
	bool bAir = false;
};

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
	/** Thrown back, and no control for a moment. */
	void Stun(float Seconds, const FVector& Push);
	bool IsStunned() const { return StunLeft > 0; }
	/** Rattles the camera, 1 for a full crash. */
	void Shake(float Strength) { Rattle = FMath::Max(Rattle, Strength); }
	bool bAlwaysRun = false; // Self test
	int32 Riders = 0; // The camera steps back for a tall tower

	static constexpr int32 MaxFlaps = 8;

private:
	void ReadInput(float DeltaTime);

	UPROPERTY() TObjectPtr<class USpringArmComponent> Arm;
	UPROPERTY() TObjectPtr<class UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<UAnimalVisual> Visual;
	EAnimal Current = EAnimal::Donkey;
	int32 FlapsLeft = MaxFlaps;
	bool bSpaceHeld = false, bForwardHeld = false, bDash = false;
	float SinceForward = 1.f, Rattle = 0.f;
	float StunLeft = 0.f, JumpWanted = 0.f, OffGround = 0.f, SinceJump = 1.f;
};

/** Friendly animal that strolls around its home spot. */
UCLASS()
class AFarmCritter : public AActor
{
	GENERATED_BODY()
public:
	AFarmCritter();
	virtual void Tick(float DeltaTime) override;
	void Init(EAnimal InKind, float InRoam);
	/** Come over, then stroll back home. */
	void CallTo(const FVector& Spot);
	/** Run away from something loud. */
	void Flee(const FVector& From);
	EAnimal GetKind() const { return Kind; }
	FTumble Tumble;

private:
	UPROPERTY() TObjectPtr<UAnimalVisual> Visual;
	FVector Home = FVector::ZeroVector, Goal = FVector::ZeroVector;
	EAnimal Kind = EAnimal::Hen;
	float Roam = 500.f, Wait = 0.f, Speed = 90.f, Quiet = 0.f, Panic = 0.f;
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
	/** Hops onto Seat, a place on somebody's back, and stays there. */
	void RideAt(const FVector& Seat, const FRotator& Facing, float DeltaTime);
	bool IsRiding() const { return Mount >= 1.f && !Tumble.IsActive(); }
	bool IsMounting() const { return Mount > 0.f; }
	void GetOff() { Mount = 0.f; }
	FTumble Tumble;

	// Little ones are the same animals, only smaller, without the music note.
	float Size = 1.f;
	bool bQuiet = false, bGoingHome = false, bHome = false;

	EAnimal Kind = EAnimal::Dog;
	bool bJoined = false;

private:
	UPROPERTY() TObjectPtr<UAnimalVisual> Visual;
	UPROPERTY() TObjectPtr<USceneComponent> Note;
	float Age = 0.f, Speed = 0.f, Mount = 0.f;
	FVector MountFrom = FVector::ZeroVector;
};
