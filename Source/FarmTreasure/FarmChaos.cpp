#include "FarmChaos.h"
#include "FarmGame.h"
#include "FarmEffects.h"
#include "FarmFinale.h"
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
	const FLinearColor Wood(.32f, .14f, .05f), Pale(.55f, .32f, .13f), Orange(.95f, .3f, .03f), Straw(.95f, .68f, .14f);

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
	Body->SetNotifyRigidBodyCollision(true);
	Body->OnComponentHit.AddDynamic(this, &AFarmProp::Bump);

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

void AFarmProp::Bump(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, FVector Impulse, const FHitResult& Hit)
{
	const float Now = GetWorld()->GetTimeSeconds(), Hard = Impulse.Size() / FMath::Max(1.f, Body->GetMass());
	if (Now - HitAt > 8 || Now - HitAt < .15f || Now - LandedAt < .3f || Hard < 180) return;
	LandedAt = Now;
	AFarmGameMode* G = GetWorld()->GetAuthGameMode<AFarmGameMode>();
	if (!G || !G->GetChaos()) return;
	G->GetChaos()->Noise(Name.Contains(TEXT("Hay")) ? EFarmSound::Thud : bBursts ? EFarmSound::Splat : EFarmSound::Barrel, GetActorLocation(), FMath::Min(.7f, Hard / 900));
	G->GetEffects()->Dust(Hit.ImpactPoint, 3, 45);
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
	Pranks = { { TEXT("호박 10개 터뜨리기"), 10 }, { TEXT("건초 더미 8번 날리기"), 8 }, { TEXT("농부 들이받기"), 1 }, { TEXT("쫓아오는 농부 따돌리기"), 1 }, { TEXT("울타리 8칸 부수기"), 8 },
		{ TEXT("다 같이 소리쳐서 5마리 놀라게 하기"), 5 }, { TEXT("10연속 소동 피우기"), 10 }, { TEXT("사과나무를 박아 사과 떨어뜨리기"), 1 }, { TEXT("언덕 위 풍차지기 들이받기"), 1 }, { TEXT("아무거나 연못에 빠뜨리기"), 1 } };
	check(Pranks.Num() == static_cast<int32>(EPrank::Count));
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
	Heat = FMath::Min(1.f, Heat + .13f);
	HeatedAt = GetWorld()->GetTimeSeconds();
	if (Combo > Pranks[static_cast<int32>(EPrank::Combo)].Have) Did(EPrank::Combo, Combo - Pranks[static_cast<int32>(EPrank::Combo)].Have);
	const float Now = GetWorld()->GetTimeSeconds();
	if (Combo < 2 || Now - DingAt < .06f) return;
	DingAt = Now;
	const int32 Scale[] = { 0, 2, 4, 7, 9 }; // Climbs a tune while the streak lasts
	const int32 N = FMath::Min(Combo - 2, 9);
	Game->Sound(EFarmSound::Ding, .7f, FMath::Pow(2.f, (Scale[N % 5] + N / 5 * 12) / 12.f));
}

int32 AFarmChaos::CountDone() const
{
	int32 N = 0;
	for (const FPrank& P : Pranks) N += P.IsDone();
	return N;
}

void AFarmChaos::Did(EPrank Prank, int32 Times)
{
	FPrank& P = Pranks[static_cast<int32>(Prank)];
	const bool bBefore = P.IsDone();
	P.Have = FMath::Min(P.Need, P.Have + Times);
	if (bBefore || !P.IsDone()) return;
	Score += 100;
	Game->Sound(EFarmSound::Join);
	const APawn* Who = UGameplayStatics::GetPlayerPawn(this, 0);
	const bool bAll = CountDone() == Pranks.Num();
	if (Who) Game->GetEffects()->Confetti(Who->GetActorLocation() + FVector(0, 0, 150), bAll ? 160 : 40);
	if (bAll) Game->Sound(EFarmSound::Clap);
	Game->Toast(bAll ? FString(TEXT("장난을 모두 해냈어요! 이제 여러분은 전설의 사고뭉치 음악대!")) : FString::Printf(TEXT("장난 성공! %s"), P.Text));
}

void AFarmChaos::Noise(EFarmSound Sound, const FVector& At, float Volume)
{
	const APawn* Who = UGameplayStatics::GetPlayerPawn(this, 0);
	const float Near = Who ? FMath::Clamp(1.2f - FVector::Dist(Who->GetActorLocation(), At) / 3500, 0.f, 1.f) : 1.f;
	if (Near * Volume > .03f) Game->Sound(Sound, Near * Volume, FMath::FRandRange(.88f, 1.14f));
}

void AFarmChaos::Freeze(float Seconds)
{
	FrozenUntil = FPlatformTime::Seconds() + Seconds;
	UGameplayStatics::SetGlobalTimeDilation(this, .05f);
}

void AFarmChaos::LookForSplashes()
{
	for (TActorIterator<AFarmProp> It(GetWorld()); It; ++It)
	{
		if (It->bWet || It->HitAt < 0) continue;
		const FVector At = It->GetActorLocation();
		const float Water = OnGround(GetWorld(), At, true).Z;
		if (Water < OnGround(GetWorld(), At).Z + 25 || At.Z > Water + 90) continue;
		It->bWet = true;
		Noise(EFarmSound::Splash, At);
		Game->GetEffects()->Bits(FVector(At.X, At.Y, Water), 22, 13, FLinearColor(.35f, .7f, .95f), 380, TEXT("Sphere"));
		Did(EPrank::Pond);
	}
}

void AFarmChaos::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (FrozenUntil > 0 && FPlatformTime::Seconds() > FrozenUntil) { FrozenUntil = 0; UGameplayStatics::SetGlobalTimeDilation(this, 1.f); }
	if ((ComboLeft -= DeltaTime) <= 0) Combo = 0;
	if (Game && (NextLook -= DeltaTime) <= 0) { NextLook = .3f; LookForSplashes(); }
	if (Game)
	{
		if (Game->IsChased() || Game->GetFinale()->IsWild()) { Heat = FMath::Max(Heat, .85f); HeatedAt = GetWorld()->GetTimeSeconds(); }
		if (Game->LocksInput()) Heat = 0; // Talking and concerts have the tune to themselves
		else if (GetWorld()->GetTimeSeconds() - HeatedAt > 2.5f) Heat = FMath::Max(0.f, Heat - DeltaTime * .13f);
		Game->GetMusic()->SetHeat(Heat);
	}
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || !Game || Game->LocksInput()) return;
	const FAnimalSpec& S = GetAnimalSpec(P->GetKind());
	// Slowed down by something although the player pushes on: judged by the top speed of a moment ago, because the stop can take a frame or two
	const FVector Now = P->GetVelocity();
	const float Time = GetWorld()->GetTimeSeconds();
	const float Moment = FMath::Max(.25f, DeltaTime * 1.5f); // A stutter can be longer than that
	if (Now.Size2D() >= LastSpeed.Size2D() * .95f || Time - FastAt > Moment) { LastSpeed = Now; LastAt = P->GetActorLocation(); FastAt = Time; }
	const FVector Was = LastSpeed;
	const bool bBlocked = Now.Size2D() < Was.Size2D() * .5f && !P->GetCharacterMovement()->GetCurrentAcceleration().IsNearlyZero()
		&& (P->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D() | Was.GetSafeNormal2D()) > .7f && FVector::Dist2D(P->GetActorLocation(), LastAt) < Was.Size2D() * Moment + 60;
	const FVector Dir = (bBlocked ? Was : Now).GetSafeNormal2D();
	const float Speed = (bBlocked ? Was : Now).Size2D();
	AFarmEffects* Effects = Game->GetEffects();
	if (P->GetCharacterMovement()->IsMovingOnGround())
	{
		if (FallSpeed > 420) { Effects->Dust(P->GetFeet(), 5, 40); Noise(EFarmSound::Thud, P->GetFeet(), .3f); }
		FallSpeed = 0;
		if (Speed > 600 && (NextDust -= DeltaTime) <= 0) { NextDust = .08f; Effects->Dust(P->GetFeet() - Dir * 50 + FVector(0, 0, 8), 1, 38); }
	}
	else FallSpeed = -Now.Z;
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
		Noise(EFarmSound::Thud, It->GetActorLocation(), .6f);
		Effects->Bits(It->GetActorLocation(), 9, 9, FLinearColor(.95f, .93f, .88f), 260); // Feathers and wool
		P->Shake(.25f);
		++Knocked;
		Add(20);
	}
	for (AFarmRobber* R : Game->GetFinale()->GetRobbers())
	{
		if (!R->CanBeHit() || !Touches(R->GetActorLocation() + FVector(0, 0, S.HalfHeight), 35)) continue;
		Noise(EFarmSound::Kick, R->GetActorLocation());
		Noise(EFarmSound::Crash, R->GetActorLocation(), .6f);
		Effects->Dust(R->GetActorLocation() + FVector(0, 0, 60), 8, 60);
		Effects->Stars(R, 95, 2.2f);
		P->Shake(.8f);
		Freeze(.08f);
		++Knocked;
		Add(80);
		Game->GetFinale()->RobberHit(R, Loose(Dir, Speed * .8f, 120, 620) * Power);
	}
	for (TActorIterator<AFarmNeighbor> It(GetWorld()); It; ++It)
	{
		if (It->Tumble.IsActive() || !Touches(It->GetActorLocation() + FVector(0, 0, S.HalfHeight), 30)) continue;
		It->Knock(Loose(Dir, Speed * .6f, 120, 480) * Power);
		Noise(EFarmSound::Kick, It->GetActorLocation());
		Noise(EFarmSound::Barrel, It->GetActorLocation(), .5f);
		Effects->Dust(It->GetActorLocation() + FVector(0, 0, 60), 8, 60);
		Effects->Stars(*It, 95, 2.2f);
		P->Shake(.7f);
		Freeze(.07f);
		if (It->Quest == EQuest::Farmer) Did(EPrank::Farmer);
		if (It->Quest == EQuest::Miller) Did(EPrank::Miller);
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
			Noise(EFarmSound::Splat, Prop->GetActorLocation());
			Game->GetEffects()->Bits(Prop->GetActorLocation(), 14, 11, Orange, 380, TEXT("Sphere"));
			Game->GetEffects()->Bits(Prop->GetActorLocation(), 6, 7, FLinearColor(.98f, .85f, .5f), 300);
			P->Shake(.2f);
			Game->Witness(Prop->GetActorLocation());
			Prop->Destroy();
			Did(EPrank::Pumpkins);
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
			const bool bHay = Prop->Name.Contains(TEXT("Hay"));
			Noise(bHay ? EFarmSound::Thud : EFarmSound::Barrel, Prop->GetActorLocation());
			Game->GetEffects()->Bits(Hit.ImpactPoint, bHay ? 20 : 8, bHay ? 10 : 8, bHay ? Straw : Pale, 340);
			Game->GetEffects()->Dust(Hit.ImpactPoint, 5, 50);
			P->Shake(.4f);
			Game->Witness(Prop->GetActorLocation());
			if (bHay) Did(EPrank::Hay);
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
		Noise(EFarmSound::Crack, T->GetActorLocation());
		Game->GetEffects()->Bits(T->GetActorLocation() + FVector(0, 0, 80), 16, 12, Pale, 420);
		P->Shake(.5f);
		++Broken;
		Add(30);
		return;
	}
	UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(C);
	if (Many && Many->GetStaticMesh() && Many->GetStaticMesh()->GetName() == TEXT("SM_Fence") && Many->IsValidInstance(Hit.Item))
	{
		BreakFence(Many, Hit.Item, Dir, Speed);
		P->Shake(.45f);
		Did(EPrank::Fence);
		++Broken;
		Add(15);
		return;
	}
	// Whatever is left is solid. Slopes and the invisible edge of the world do not count.
	if (Hit.bStartPenetrating || Hit.ImpactNormal.Z > .35f || Speed < 650 || C->GetCollisionProfileName() == TEXT("InvisibleWall")) return;
	if ((Dir | -Hit.ImpactNormal.GetSafeNormal2D()) > .6f && Now - CrashedAt > 1.f) Crash(P, Hit, Dir);
}

void AFarmChaos::BreakFence(UInstancedStaticMeshComponent* Many, int32 Index, const FVector& Dir, float Speed)
{
	FTransform At;
	Many->GetInstanceTransform(Index, At, true);
	Many->RemoveInstance(Index);
	Gaps.Add({ Many, At, float(GetWorld()->GetTimeSeconds()) });
	AFarmDebris* D = GetWorld()->SpawnActor<AFarmDebris>(At.GetLocation(), FRotator(0, At.Rotator().Yaw, 0));
	for (float X : { -140.f, 0.f }) D->AddPiece(TEXT("Cube"), FVector(X, 0, 55), FVector(16, 16, 110), Wood, Loose(Dir, Speed * .6f, 150, 300));
	for (float X : { -75.f, 75.f }) for (float Z : { 45.f, 85.f }) D->AddPiece(TEXT("Cube"), FVector(X, 0, Z), FVector(140, 7, 14), Pale, Loose(Dir, Speed * .9f, 250, 420));
	Noise(EFarmSound::Crack, At.GetLocation());
	Game->GetEffects()->Bits(At.GetLocation() + FVector(0, 0, 60), 14, 9, Pale, 360);
	Game->GetEffects()->Dust(At.GetLocation() + FVector(0, 0, 30), 5, 55);
	Game->Witness(At.GetLocation());
}

int32 AFarmChaos::Topple(const FVector& Away)
{
	int32 Fell = 0;
	for (AFarmBuddy* B : Game->GetBuddies())
	{
		if (!B->bJoined || !B->IsMounting()) continue;
		// Backwards and to the sides, never through the wall
		B->Tumble.Start(Loose(Away, 260, 330, 480 + Fell * 70));
		Game->GetEffects()->Stars(B, 45, 2.4f);
		if (Fell++ == 0) Call(GetWorld(), B->Kind, B->GetActorLocation(), .8f, 1.15f);
	}
	return Fell;
}

void AFarmChaos::Caught(AFarmPlayer* P, const FVector& By)
{
	const FVector Away = (P->GetActorLocation() - By).GetSafeNormal2D();
	P->Stun(.9f, Away * 380 + FVector(0, 0, 280));
	P->Shake(.8f);
	LastSpeed = FVector::ZeroVector;
	Topple(Away);
	const int32 Lost = FMath::Min(Score, 100);
	Score -= Lost;
	Combo = 0;
	Game->GetEffects()->Dust(P->GetActorLocation(), 12, 80);
	Game->GetEffects()->Stars(P, 90, 1.6f);
	Game->Sound(EFarmSound::Caught);
	Game->Toast(FString::Printf(TEXT("농부에게 붙잡혔어요! 소동 -%d"), Lost));
}

void AFarmChaos::Crash(AFarmPlayer* P, const FHitResult& Hit, const FVector& Dir)
{
	CrashedAt = GetWorld()->GetTimeSeconds();
	++Crashes;
	LastSpeed = FVector::ZeroVector;
	P->Stun(.55f, -Dir * 420 + FVector(0, 0, 260));
	const int32 Fell = Topple(-Dir);
	Noise(Fell ? EFarmSound::Crash : EFarmSound::Kick, P->GetActorLocation());
	Game->GetEffects()->Dust(Hit.ImpactPoint, 12, 75);
	Game->GetEffects()->Stars(P, 90, 1.3f);
	P->Shake(1.f);
	Freeze(.09f);
	if (Fell) Game->Toast(TEXT("와르르! 탑이 무너졌어요"));
	Add(Fell ? 40 : 5);

	const UStaticMeshComponent* M = Cast<UStaticMeshComponent>(Hit.GetComponent());
	if (M && M->GetStaticMesh() && M->GetStaticMesh()->GetName().StartsWith(TEXT("SM_Farm_Tree")))
	{
		Did(EPrank::Apples);
		Game->GetEffects()->Bits(Hit.GetActor()->GetActorLocation() + FVector(0, 0, 380), 26, 14, FLinearColor(.12f, .4f, .08f), 260);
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
	Game->GetEffects()->Dust(L, 6, 60, FLinearColor(.95f, .95f, .9f));
	P->Shake(.3f);
	Did(EPrank::Scare, Scared);
	if (Scared) Add(5 * Scared);
}
