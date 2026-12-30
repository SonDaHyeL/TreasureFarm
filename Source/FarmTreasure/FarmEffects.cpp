#include "FarmEffects.h"
#include "FarmAnimals.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

AFarmEffects::AFarmEffects()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

int32 AFarmEffects::CountFlying() const
{
	int32 N = 0;
	for (const FBit& B : All) N += B.Age < B.Life;
	return N;
}

AFarmEffects::FBit* AFarmEffects::Take(const TCHAR* Shape, const FVector& At, const FVector& Size, FLinearColor Color, float Life)
{
	FBit* B = All.FindByPredicate([Shape](const FBit& X) { return X.Age >= X.Life && X.Kind == Shape; });
	if (!B)
	{
		if (All.Num() >= 320) return nullptr;
		B = &All.AddDefaulted_GetRef();
		B->Look = AddShape(this, RootComponent, FCString::Strcmp(Shape, TEXT("Cloud")) ? Shape : TEXT("Sphere"), At, Size, Color);
		B->Look->SetCastShadow(false);
	}
	UStaticMeshComponent* Look = B->Look.Get();
	*B = FBit();
	B->Look = Look;
	B->Kind = Shape;
	B->Size = Size;
	B->Life = Life;
	Look->SetWorldLocationAndRotation(At, FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0));
	Look->SetVisibility(true);
	if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(Look->GetMaterial(0))) M->SetVectorParameterValue(TEXT("Color"), Color);
	return B;
}

// Kept apart from the solid balls, because the look differs. Made by Tools/make_effects.py
static void Soften(UStaticMeshComponent* Look, FLinearColor Color)
{
	UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(Look->GetMaterial(0));
	UMaterialInterface* Soft = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Farm/Effects/M_Puff.M_Puff"));
	if (!Soft || (M && M->Parent == Soft)) return;
	M = UMaterialInstanceDynamic::Create(Soft, Look);
	Look->SetMaterial(0, M);
	M->SetVectorParameterValue(TEXT("Color"), Color);
}

void AFarmEffects::Smoke(const FVector& At)
{
	const FLinearColor Grey(.75f, .75f, .78f);
	FBit* B = Take(TEXT("Cloud"), At, FVector(260, 260, 210) * FMath::FRandRange(.8f, 1.2f), Grey, 6.f);
	if (!B) return;
	Soften(B->Look.Get(), Grey);
	B->bCloud = B->bSmoke = true;
	B->Speed = FVector(70, 40, 330);
}

void AFarmEffects::Dust(const FVector& At, int32 Count, float Size, FLinearColor Color)
{
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector Out = FVector(FMath::VRand() * FVector(1, 1, .4f));
		const FVector Drift = Out * Size * 2.2f + FVector(0, 0, 45);
		const float Life = FMath::FRandRange(.35f, .6f);
		for (int32 k = 0; k < 3; ++k) // Three flat lumps grown together read as a cloud, one ball as a pebble
		{
			const float S = Size * FMath::FRandRange(.5f, .95f);
			FBit* B = Take(TEXT("Cloud"), At + Out * Size * .5f + FMath::VRand() * FVector(1, 1, .25f) * Size * .4f, FVector(S * 1.3f, S * 1.3f, S * .7f), Color * FMath::FRandRange(.95f, 1.05f), Life);
			if (!B) return;
			B->Look->SetWorldRotation(FRotator::ZeroRotator);
			B->bCloud = true;
			Soften(B->Look.Get(), Color);
			B->Speed = Drift;
		}
	}
}

void AFarmEffects::Bits(const FVector& At, int32 Count, float Size, FLinearColor Color, float Speed, const TCHAR* Shape)
{
	const bool bRound = FCString::Strcmp(Shape, TEXT("Sphere")) == 0;
	for (int32 i = 0; i < Count; ++i)
	{
		const float S = Size * FMath::FRandRange(.6f, 1.3f);
		FBit* B = Take(Shape, At + FMath::VRand() * 25, bRound ? FVector(S) : FVector(S * 2.2f, S * .5f, S * .3f), Color * FMath::FRandRange(.8f, 1.2f), FMath::FRandRange(.7f, 1.3f));
		if (!B) return;
		B->Gravity = 950;
		B->Speed = FMath::VRand() * FVector(1, 1, .5f) * Speed + FVector(0, 0, Speed * FMath::FRandRange(.5f, 1.2f));
		B->Spin = FRotator(FMath::FRandRange(-700.f, 700.f), FMath::FRandRange(-700.f, 700.f), 0);
	}
}

void AFarmEffects::Confetti(const FVector& At, int32 Count)
{
	for (int32 i = 0; i < Count; ++i)
	{
		FBit* B = Take(TEXT("Cube"), At, FVector(13, 9, 1.5f), FLinearColor::MakeFromHSV8(FMath::RandRange(0, 255), 210, 255), FMath::FRandRange(1.6f, 2.8f));
		if (!B) return;
		B->Gravity = 420;
		B->Speed = FMath::VRand() * FVector(330, 330, 80) + FVector(0, 0, FMath::FRandRange(380.f, 680.f));
		B->Spin = FRotator(FMath::FRandRange(-600.f, 600.f), FMath::FRandRange(-600.f, 600.f), 0);
	}
}

void AFarmEffects::Stars(AActor* Who, float Height, float Seconds)
{
	for (int32 i = 0; i < 4; ++i)
	{
		FBit* B = Take(i % 2 ? TEXT("Cube") : TEXT("Sphere"), Who->GetActorLocation(), FVector(i % 2 ? 11 : 9), FLinearColor(1.f, .75f, .05f), Seconds);
		if (!B) return;
		B->Around = Who;
		B->Height = Height;
		B->Phase = i * PI / 2;
	}
}

void AFarmEffects::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	for (FBit& B : All)
	{
		if (B.Age >= B.Life) continue;
		UStaticMeshComponent* Look = B.Look.Get();
		if (!Look) continue;
		B.Age += DeltaTime;
		if (B.Age >= B.Life || (B.Height > 0 && !B.Around.IsValid())) { B.Age = B.Life; Look->SetVisibility(false); continue; }
		const float A = B.Age / B.Life;
		if (B.Around.IsValid())
		{
			const float Turn = B.Phase + B.Age * 7;
			Look->SetWorldLocation(B.Around->GetActorLocation() + FVector(FMath::Cos(Turn) * 38, FMath::Sin(Turn) * 38, B.Height + FMath::Sin(Turn * 2) * 5));
		}
		else
		{
			B.Speed.Z -= B.Gravity * DeltaTime;
			if (B.bCloud && !B.bSmoke) B.Speed *= FMath::Exp(-3 * DeltaTime);
			Look->AddWorldOffset(B.Speed * DeltaTime);
			Look->AddLocalRotation(B.Spin * DeltaTime);
		}
		const float Scale = B.bCloud ? FMath::Sin(FMath::Pow(A, .5f) * PI) * 1.1f : FMath::Min(1.f, (1 - A) * 4);
		Look->SetWorldScale3D(B.Size / 100 * FMath::Max(.01f, Scale));
	}
}
