#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "FarmPerson.generated.h"

/** One piece of clothing, hair or face from Tools/import_people.py */
struct FFarmWear
{
	const TCHAR* Part;
	FLinearColor Tint = FLinearColor::White;
};

/** Somebody on two legs, dressed from parts and moved by a few angles. Looks along X, feet at the origin. */
UCLASS()
class UFarmPerson : public USceneComponent
{
	GENERATED_BODY()
public:
	void Dress(TArrayView<const FFarmWear> Clothes);
	void Wear(const FFarmWear& Item);
	/** Degrees from hanging down to the front; positive elbows and knees bend the natural way. */
	struct FPose { float LegL = 0, LegR = 0, KneeL = 0, KneeR = 0, ArmL = 0, ArmR = 0, ElbowL = 12, ElbowR = 12, Spread = .22f, Lean = 0; };
	void Pose(const FPose& P);
	/** The pose in the middle of a walk or a run. */
	static FPose Walk(float Stride, float Swing);
	enum class EFace : uint8 { Usual, Happy, Angry };
	void Look(EFace Face);
	/** Hangs a shape on the head, in centimetres from the ground of somebody standing. */
	class UStaticMeshComponent* OnHead(const TCHAR* Shape, FVector At, FVector Size, FLinearColor Color, FRotator Turn = FRotator::ZeroRotator);

private:
	void Point(FName Bone, FName Child, const FVector& Way);
	FTransform Rest(FName Bone) const;
	UPROPERTY() TObjectPtr<class UPoseableMeshComponent> Main;
	UPROPERTY() TArray<TObjectPtr<class USkeletalMeshComponent>> Parts;
	UPROPERTY() TArray<TObjectPtr<class USkeletalMeshComponent>> Faces;
};
