#include "FarmChaos.h"
#include "FarmGame.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
	const FLinearColor Wood(.32f, .14f, .05f), Pale(.55f, .32f, .13f), Orange(.95f, .3f, .03f);

	FVector Loose(const FVector& Dir, float Forward, float Side, float Up)
	{
		return Dir * Forward * FMath::FRandRange(.7f, 1.2f) + FVector(-Dir.Y, Dir.X, 0) * FMath::FRandRange(-Side, Side) + FVector(0, 0, Up * FMath::FRandRange(.7f, 1.2f));
	}
}

// ---------------------------------------------------------------- Loose things

void AFarmProp::TakeOver(AStaticMeshActor* Original, bool bRound, bool bInBursts, float Mass)
{
	const UStaticMeshComponent* Old = Original->GetStaticMeshComponent();
	const FTransform At = Original->GetActorTransform();
	const FBox Box = Old->GetStaticMesh()->GetBoundingBox();
	const FVector Middle = Box.GetCenter() * At.GetScale3D(), Extent = Box.GetExtent() * At.GetScale3D();
	Name = Old->GetStaticMesh()->GetName();
	bBursts = bInBursts;
	// The packs' meshes have no simple shape to simulate with, so a box or a ball carries them.
	if (bRound)
	{
		USphereComponent* Ball = NewObject<USphereComponent>(this);
		Ball->InitSphereRadius(Extent.Z);
		Body = Ball;
	}
	else
	{
		UBoxComponent* Crate = NewObject<UBoxComponent>(this);
		Crate->InitBoxExtent(Extent);
		Body = Crate;
	}
	SetRootComponent(Body);
	Body->SetWorldLocationAndRotation(At.GetLocation() + At.GetRotation().RotateVector(Middle), At.GetRotation());
	Body->SetCollisionProfileName(TEXT("PhysicsActor"));
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Body->CanCharacterStepUpOn = ECB_No;
	Body->BodyInstance.bStartAwake = false;
	Body->RegisterComponent();
	Body->SetSimulatePhysics(true);
	Body->SetMassOverrideInKg(NAME_None, Mass);
	Body->SetLinearDamping(.25f);
	Body->SetAngularDamping(bRound ? .7f : .4f);
	Body->PutRigidBodyToSleep();

	UStaticMeshComponent* Look = NewObject<UStaticMeshComponent>(this);
	Look->SetMobility(EComponentMobility::Movable);
	Look->SetStaticMesh(Old->GetStaticMesh());
	for (int32 i = 0; i < Old->GetNumMaterials(); ++i) Look->SetMaterial(i, Old->GetMaterial(i));
	Look->SetupAttachment(Body);
	Look->SetRelativeLocation(-Middle);
	Look->SetRelativeScale3D(At.GetScale3D());
	Look->SetCollisionProfileName(TEXT("NoCollision"));
	Look->RegisterComponent();
	Original->Destroy();
}

AFarmDebris::AFarmDebris()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	InitialLifeSpan = 7.f;
}

void AFarmDebris::AddPiece(const TCHAR* Shape, const FVector& Offset, const FVector& Size, FLinearColor Color, const FVector& Speed)
{
	UStaticMeshComponent* C = AddShape(this, RootComponent, Shape, Offset, Size, Color, FRotator(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 0), true);
	C->SetCollisionProfileName(TEXT("PhysicsActor"));
	C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); // Never in anybody's way
	C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	C->SetSimulatePhysics(true);
	C->SetPhysicsLinearVelocity(Speed);
	C->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 500);
}

// ---------------------------------------------------------------- Ramming

AFarmChaos::AFarmChaos() { PrimaryActorTick.bCanEverTick = true; }

void AFarmChaos::Setup(AFarmGameMode* InGame)
{
	Game = InGame;
	struct FLoose { const TCHAR* Mesh; bool bRound, bBursts; float Mass; };
	const FLoose Kinds[] = { { TEXT("SM_Hay_01"), true, false, 60 }, { TEXT("SM_Hay_02"), false, false, 50 }, { TEXT("SM_Barrel_01"), false, false, 40 }, { TEXT("SM_Pumpkin_01"), true, true, 12 },
		{ TEXT("SM_Sign"), false, false, 30 }, { TEXT("SM_Feeder_01"), false, false, 50 }, { TEXT("Cart"), false, false, 90 }, { TEXT("Firewood_03"), false, false, 40 } };
	TArray<TPair<AStaticMeshActor*, const FLoose*>> Take;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMesh* M = It->GetStaticMeshComponent()->GetStaticMesh();
		for (const FLoose& K : Kinds) if (M && M->GetName() == K.Mesh) Take.Emplace(*It, &K);
	}
	for (const auto& T : Take) GetWorld()->SpawnActor<AFarmProp>()->TakeOver(T.Key, T.Value->bRound, T.Value->bBursts, T.Value->Mass);
}

void AFarmChaos::Add(int32 Points)
{
	Combo = ComboLeft > 0 ? Combo + 1 : 1;
	ComboLeft = 2.5f;
	Score += Points * FMath::Min(Combo, 10);
}

void AFarmChaos::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if ((ComboLeft -= DeltaTime) <= 0) Combo = 0;
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || !Game || Game->LocksInput()) return;
	const FAnimalSpec& S = GetAnimalSpec(P->GetKind());
	// Stopped dead between two frames: a stutter carried the donkey right up to something, so it still counts as a hit
	const FVector Now = P->GetVelocity(), Was = LastSpeed;
	const bool bBlocked = Now.Size2D() < Was.Size2D() * .5f && FVector::Dist2D(P->GetActorLocation(), LastAt) < Was.Size2D() * DeltaTime + 60;
	LastSpeed = Now;
	LastAt = P->GetActorLocation();
	const FVector Dir = (bBlocked ? Was : Now).GetSafeNormal2D();
	const float Speed = (bBlocked ? Was : Now).Size2D();
	if (Speed < 200) return;

	// Look just ahead, so things are already flying when the donkey gets there and never stop it dead.
	FCollisionQueryParams Query;
	Query.AddIgnoredActor(P);
	const FVector From = P->GetActorLocation() + FVector(0, 0, S.HalfHeight * .3f);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(S.Radius, FMath::Max(S.Radius, S.HalfHeight * .75f));
	const int32 Before = Broken + Knocked;
	for (int32 i = 0; i < 4; ++i)
	{
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, From, From + Dir * (Speed * FMath::Min(DeltaTime, .05f) + 25), FQuat::Identity, ECC_Pawn, Shape, Query)) break;
		Handle(P, Hit, Dir, Speed);
		if (Hit.GetComponent()) Query.AddIgnoredComponent(Hit.GetComponent());
	}

	if (bBlocked && Broken + Knocked > Before) P->GetCharacterMovement()->Velocity = LastSpeed = Dir * Speed * .9f; // Straight on through
	if (Speed < S.Walk + 80) return;
	const float Power = P->GetKind() == EAnimal::Donkey ? 1.f : .6f;
	auto Touches = [&](const FVector& At, float Radius) { return FVector::Dist2D(At, P->GetActorLocation()) < S.Radius + Radius + 25 && FMath::Abs(At.Z - P->GetActorLocation().Z) < 160; };
	for (TActorIterator<AFarmCritter> It(GetWorld()); It; ++It)
	{
		if (It->Tumble.IsActive() || !Touches(It->GetActorLocation(), GetAnimalSpec(It->GetKind()).Radius)) continue;
		It->Tumble.Start(Loose(Dir, Speed * .9f, 200, 620) * Power);
		Call(GetWorld(), It->GetKind(), It->GetActorLocation(), .7f, 1.2f);
		++Knocked;
		Add(20);
	}
	for (TActorIterator<AFarmNeighbor> It(GetWorld()); It; ++It)
	{
		if (It->Tumble.IsActive() || !Touches(It->GetActorLocation() + FVector(0, 0, S.HalfHeight), 30)) continue;
		It->Knock(Loose(Dir, Speed * .6f, 120, 480) * Power);
		Game->Sound(EFarmSound::Kick);
		++Knocked;
		Add(50);
	}
}

void AFarmChaos::Handle(AFarmPlayer* P, const FHitResult& Hit, const FVector& Dir, float Speed)
{
	UPrimitiveComponent* C = Hit.GetComponent();
	if (!C) return;
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bRam = P->GetKind() == EAnimal::Donkey && Speed > 550;
	if (AFarmProp* Prop = Cast<AFarmProp>(Hit.GetActor()))
	{
		if (Now - Prop->HitAt < .4f) return;
		Prop->HitAt = Now;
		if (Prop->bBursts && bRam)
		{
			AFarmDebris* D = GetWorld()->SpawnActor<AFarmDebris>(Prop->GetActorLocation(), FRotator::ZeroRotator);
			for (int32 i = 0; i < 7; ++i) D->AddPiece(i % 2 ? TEXT("Sphere") : TEXT("Cube"), FMath::VRand() * 20, FVector(FMath::FRandRange(14.f, 28.f)), Orange * FMath::FRandRange(.7f, 1.f), Loose(Dir, Speed * .8f, 350, 380));
			Prop->Destroy();
			Game->Sound(EFarmSound::Dig);
			++Broken;
			Add(10);
			return;
		}
		const float Power = P->GetKind() == EAnimal::Donkey ? 1.35f : P->GetKind() == EAnimal::Dog ? .8f : .5f;
		const FVector Fly = Loose(Dir, Speed * Power, bRam ? 200 : 40, bRam ? 420 : 60);
		Prop->Body->SetPhysicsLinearVelocity(Fly);
		Prop->Body->SetPhysicsAngularVelocityInDegrees(FVector(-Dir.Y, Dir.X, 0) * Speed * .5f + FMath::VRand() * (bRam ? 160 : 20));
		if (bRam)
		{
			Game->Sound(EFarmSound::Kick);
			++Knocked;
			Add(10);
		}
		return;
	}
	if (!bRam) return;
	if (AFarmTreasure* T = Cast<AFarmTreasure>(Hit.GetActor()))
	{
		if (T->bRevealed || T->Hide != EHide::Crate) return;
		AFarmDebris* D = GetWorld()->SpawnActor<AFarmDebris>(T->GetActorLocation() + FVector(0, 0, 80), FRotator::ZeroRotator);
		for (int32 i = 0; i < 10; ++i) D->AddPiece(TEXT("Cube"), FMath::VRand() * 50, FVector(95, 20, 7), i % 2 ? Wood : Pale, Loose(Dir, Speed * .7f, 350, 420));
		T->Reveal();
		Game->Sound(EFarmSound::Kick);
		++Broken;
		Add(30);
		return;
	}
	UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(C);
	if (Many && Many->GetStaticMesh() && Many->GetStaticMesh()->GetName() == TEXT("SM_Fence") && Many->IsValidInstance(Hit.Item))
	{
		FTransform At;
		Many->GetInstanceTransform(Hit.Item, At, true);
		Many->RemoveInstance(Hit.Item);
		AFarmDebris* D = GetWorld()->SpawnActor<AFarmDebris>(At.GetLocation(), FRotator(0, At.Rotator().Yaw, 0));
		for (float X : { -140.f, 0.f }) D->AddPiece(TEXT("Cube"), FVector(X, 0, 55), FVector(16, 16, 110), Wood, Loose(Dir, Speed * .6f, 150, 300));
		for (float X : { -75.f, 75.f }) for (float Z : { 45.f, 85.f }) D->AddPiece(TEXT("Cube"), FVector(X, 0, Z), FVector(140, 7, 14), Pale, Loose(Dir, Speed * .9f, 250, 420));
		Game->Sound(EFarmSound::Kick);
		++Broken;
		Add(15);
		return;
	}
	// Whatever is left is solid. Slopes and the invisible edge of the world do not count.
	if (Hit.bStartPenetrating || Hit.ImpactNormal.Z > .35f || Speed < 650 || C->GetCollisionProfileName() == TEXT("InvisibleWall")) return;
	if ((Dir | -Hit.ImpactNormal.GetSafeNormal2D()) > .6f && Now - CrashedAt > 1.f) Crash(P, Hit, Dir);
}

void AFarmChaos::Crash(AFarmPlayer* P, const FHitResult& Hit, const FVector& Dir)
{
	CrashedAt = GetWorld()->GetTimeSeconds();
	++Crashes;
	LastSpeed = FVector::ZeroVector;
	P->Stun(.55f, -Dir * 420 + FVector(0, 0, 260));
	int32 Fell = 0;
	for (AFarmBuddy* B : Game->GetBuddies())
	{
		if (!B->bJoined || !B->IsMounting()) continue;
		// Backwards and to the sides, never through the wall
		B->Tumble.Start(Loose(-Dir, 260, 330, 480 + Fell * 70));
		if (Fell++ == 0) Call(GetWorld(), B->Kind, B->GetActorLocation(), .8f, 1.15f);
	}
	Game->Sound(EFarmSound::Kick);
	if (Fell) Game->Toast(TEXT("와르르! 탑이 무너졌어요"));
	Add(Fell ? 40 : 5);

	const UStaticMeshComponent* M = Cast<UStaticMeshComponent>(Hit.GetComponent());
	if (M && M->GetStaticMesh() && M->GetStaticMesh()->GetName().StartsWith(TEXT("SM_Farm_Tree")))
	{
		AFarmDebris* D = GetWorld()->SpawnActor<AFarmDebris>(Hit.GetActor()->GetActorLocation() + FVector(0, 0, 300), FRotator::ZeroRotator);
		for (int32 i = 0; i < 8; ++i)
		{
			const FVector Around = FVector(FMath::VRand()).GetSafeNormal2D() * 160;
			D->AddPiece(TEXT("Sphere"), Around, FVector(18), FLinearColor(.8f, .03f, .02f), Around * .6f);
		}
	}
}

void AFarmChaos::Shout(AFarmPlayer* P)
{
	const FVector L = P->GetActorLocation();
	TArray<EAnimal> Choir = { P->GetKind() };
	for (const AFarmBuddy* B : Game->GetBuddies()) if (B->IsRiding()) Choir.Add(B->Kind);
	const TCHAR* Cries[] = { TEXT("히힝!"), TEXT("멍멍!"), TEXT("야옹!"), TEXT("꼬끼오!") };
	FString Text;
	for (int32 i = 0; i < Choir.Num(); ++i)
	{
		const EAnimal K = Choir[i];
		Text += FString(i ? TEXT(" ") : TEXT("")) + Cries[static_cast<int32>(K)];
		if (i == 0) { Call(GetWorld(), K, L, .8f); continue; }
		FTimerHandle Later; // One after another, so each voice can be heard
		GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, K, P = TWeakObjectPtr<AFarmPlayer>(P)] { if (P.IsValid()) Call(GetWorld(), K, P->GetActorLocation(), .7f); }), i * .35f, false);
	}
	Game->Toast(Text);
	const float Reach = 500.f + 300.f * Choir.Num();
	int32 Scared = 0;
	for (TActorIterator<AFarmCritter> It(GetWorld()); It; ++It) if (FVector::Dist2D(It->GetActorLocation(), L) < Reach) { It->Flee(L); ++Scared; }
	for (TActorIterator<AFarmNeighbor> It(GetWorld()); It; ++It) if (FVector::Dist2D(It->GetActorLocation(), L) < Reach) { It->Startle(); ++Scared; }
	if (Scared) Add(5 * Scared);
}
