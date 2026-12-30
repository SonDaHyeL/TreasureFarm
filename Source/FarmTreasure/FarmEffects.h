#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FarmEffects.generated.h"

/** Dust, straw, splinters, stars and confetti, made of simple shapes so they match the farm. */
UCLASS()
class AFarmEffects : public AActor
{
	GENERATED_BODY()
public:
	AFarmEffects();
	virtual void Tick(float DeltaTime) override;
	/** Soft clouds that swell and shrink away. */
	void Dust(const FVector& At, int32 Count, float Size, FLinearColor Color = FLinearColor(.72f, .46f, .2f));
	/** Little things that fly up and fall down. */
	void Bits(const FVector& At, int32 Count, float Size, FLinearColor Color, float Speed, const TCHAR* Shape = TEXT("Cube"));
	/** Stars circling above somebody's head. */
	void Stars(AActor* Who, float Height, float Seconds);
	/** One slow cloud from a chimney, seen from afar. */
	void Smoke(const FVector& At);
	void Confetti(const FVector& At, int32 Count);
	int32 CountFlying() const;

private:
	struct FBit
	{
		TWeakObjectPtr<class UStaticMeshComponent> Look;
		FName Kind; // An engine shape, or "Cloud"
		FVector Speed = FVector::ZeroVector, Size = FVector::ZeroVector;
		FRotator Spin = FRotator::ZeroRotator;
		TWeakObjectPtr<AActor> Around;
		float Age = 0, Life = 0, Gravity = 0, Phase = 0, Height = 0;
		bool bCloud = false, bSmoke = false;
	};
	/** A shape that is not in use, or null when there are too many already. */
	FBit* Take(const TCHAR* Shape, const FVector& At, const FVector& Size, FLinearColor Color, float Life);
	TArray<FBit> All;
};
