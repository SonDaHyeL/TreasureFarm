#include "FarmFinale.h"
#include "FarmGame.h"
#include "FarmEffects.h"
#include "FarmPerson.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const FVector FireAt(-500, -10000, 0), HouseAt(650, -9850, 0); // The clearing, as in Tools/farm_land.py
	constexpr float HouseYaw = 97.f, HouseSize = 1.75f;

	/** A shape that shines by itself. The material is made by Tools/make_effects.py */
	UStaticMeshComponent* AddGlow(AActor* Owner, USceneComponent* Parent, const TCHAR* Shape, FVector At, FVector Size, FLinearColor Color, FRotator Turn = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* C = AddShape(Owner, Parent, Shape, At, Size, Color, Turn);
		C->SetCastShadow(false);
		if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Farm/Effects/M_Glow.M_Glow")))
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Glow, C);
			M->SetVectorParameterValue(TEXT("Color"), Color);
			C->SetMaterial(0, M);
		}
		return C;
	}
}

// ---------------------------------------------------------------- Robber

AFarmRobber::AFarmRobber()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
}

void AFarmRobber::Init(int32 Index, const FVector& InFire, const FVector& InHouse)
{
	bBoss = Index == 0;
	HitsLeft = bBoss ? 2 : 1;
	Fire = InFire;
	House = InHouse;
	const float Around[] = { -25.f, 42.f, -92.f }; // On the far side of the fire, facing whoever sneaks up
	Seat = OnGround(GetWorld(), Fire + FRotator(0, Around[Index % 3], 0).Vector() * 235);
	Person = NewObject<UFarmPerson>(this);
	Person->SetupAttachment(Body);
	Person->RegisterComponent();
	const FLinearColor Dark(.02f, .02f, .025f), Cloth(.45f, .3f, .14f);
	if (bBoss) Person->Dress(TArray<FFarmWear>{ { TEXT("Outwear_036"), FLinearColor(.22f, .1f, 1.f) }, { TEXT("Pants_014") }, { TEXT("Shoe_Sneakers_009"), FLinearColor(.12f, .1f, .1f) }, { TEXT("Gloves_014") }, { TEXT("Hat_057") }, { TEXT("Moustache_002"), FLinearColor(.1f, .1f, .1f) } });
	else if (Index == 1) Person->Dress(TArray<FFarmWear>{ { TEXT("Costume_6_001") }, { TEXT("Pants_014") }, { TEXT("Gloves_014") }, { TEXT("Shoe_Sneakers_009"), FLinearColor(.2f, .17f, .15f) } });
	else Person->Dress(TArray<FFarmWear>{ { TEXT("Outwear_029"), FLinearColor(.45f, .45f, .5f) }, { TEXT("Pants_014") }, { TEXT("Hat_049"), FLinearColor(.6f, .55f, .6f) }, { TEXT("Shoe_Slippers_002") } });
	if (!bBoss)
	{
		Person->OnHead(TEXT("Cylinder"), FVector(1, 0, 163), FVector(25.5f, 25.5f, 7), Dark); // Mask
		for (float Y : { -4.5f, 4.5f })
		{
			Person->OnHead(TEXT("Sphere"), FVector(12.3f, Y, 163), FVector(4, 5, 5.5f), FLinearColor::White);
			Person->OnHead(TEXT("Sphere"), FVector(14, Y, 163), FVector(2, 2.4f, 2.8f), Dark);
		}
	}
	AddShape(this, Body, TEXT("Sphere"), FVector(-36, 0, 100), FVector(44, 44, 54), Cloth); // The loot
	AddShape(this, Body, TEXT("Cone"), FVector(-36, 0, 132), FVector(20, 20, 18), Cloth);
	Person->Look(bBoss ? UFarmPerson::EFace::Angry : UFarmPerson::EFace::Happy);
	SetActorScale3D(FVector(bBoss ? 1.2f : 1.f));
	Show(false);
}

void AFarmRobber::Show(bool bOn) { SetActorHiddenInGame(!bOn); }

void AFarmRobber::Sit()
{
	Mode = EMode::Sitting;
	Feet = Seat;
	SetActorLocationAndRotation(Feet, FRotator(0, (Fire - Feet).Rotation().Yaw, 0));
	Show(true);
}

void AFarmRobber::Panic()
{
	if (Mode != EMode::Sitting) return;
	Mode = EMode::Panicking;
	Leap = 1.f;
	Person->Look(UFarmPerson::EFace::Usual);
	Left = .55f;
	GoalLeft = 0;
}

bool AFarmRobber::Hit(const FVector& Speed)
{
	--HitsLeft;
	const float Middle = 88 * GetActorScale3D().Z;
	SetActorLocation(Feet + FVector(0, 0, Middle));
	Body->SetRelativeLocation(FVector(0, 0, -88));
	Tumble.Start(Speed);
	Mode = IsBeaten() ? EMode::Leaving : EMode::Panicking;
	Left = 4.5f;
	return IsBeaten();
}

void AFarmRobber::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Mode == EMode::Hidden || Mode == EMode::Gone) return;
	Age += DeltaTime;
	const float Scale = GetActorScale3D().Z;
	if (Tumble.IsActive())
	{
		if (Tumble.Tick(this, 88 * Scale, 28 * Scale, DeltaTime))
		{
			Feet = OnGround(GetWorld(), GetActorLocation());
			SetActorLocationAndRotation(Feet, FRotator(0, GetActorRotation().Yaw, 0));
			if (Mode == EMode::Panicking) Left = 0;
		}
		return;
	}
	float Moving = 0, Low = 0;
	const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	bool bFence = false;
	Leap = FMath::Max(0.f, Leap - DeltaTime * 1.8f);
	if (Mode == EMode::Sitting) Low = 74;
	else if (Mode == EMode::Panicking && (Left -= DeltaTime) <= 0 && P)
	{
		// Round and round the clearing, always away from the donkey
		GoalLeft -= DeltaTime;
		const float Near = FVector::Dist2D(P->GetActorLocation(), Feet);
		if (GoalLeft <= 0 || FVector::Dist2D(Goal, Feet) < 90)
		{
			float Best = -MAX_flt;
			for (int32 i = 0; i < 14; ++i)
			{
				const FVector Spot = Fire + FRotator(0, FMath::FRandRange(0.f, 360.f), 0).Vector() * FMath::FRandRange(350.f, 1000.f);
				if (FVector::Dist2D(Spot, House) < 620) continue;
				const float Good = FMath::Min(1200., FVector::Dist2D(Spot, P->GetActorLocation())) - .3f * FVector::Dist2D(Spot, Feet) + FMath::FRandRange(0.f, 250.f);
				if (Good > Best) { Best = Good; Goal = Spot; }
			}
			GoalLeft = Near < 600 ? .8f : 2.f;
		}
		Moving = bBoss ? 480 : 540;
		if (!StepAround(this, Feet, Side, Goal, Moving, DeltaTime, bFence)) GoalLeft = 0;
	}
	else if (Mode == EMode::Leaving)
	{
		// Off into the woods and never seen again
		Left -= DeltaTime;
		Moving = 760;
		const FVector Out = Feet + (Feet - Fire).GetSafeNormal2D() * 800;
		if (!StepAround(this, Feet, Side, Out, Moving, DeltaTime, bFence) || Left <= 0)
		{
			if (AFarmGameMode* G = GetWorld()->GetAuthGameMode<AFarmGameMode>()) G->GetEffects()->Dust(Feet + FVector(0, 0, 60), 8, 70);
			Mode = EMode::Gone;
			Show(false);
			return;
		}
	}
	Stride += Moving * DeltaTime * .024f;
	const bool bRun = Moving > 0;
	UFarmPerson::FPose Q = UFarmPerson::Walk(Stride, bRun ? 52 : 0);
	if (Low > 0)
	{
		Q.LegL = 98; Q.LegR = 88; Q.KneeL = 62; Q.KneeR = 40;
		Q.ArmL = 38 + FMath::Sin(Age * 2 + Seat.X) * 8; Q.ArmR = 52 + FMath::Sin(Age * 3.1f + Seat.Y) * 16;
		Q.ElbowL = 40; Q.ElbowR = 55;
	}
	else // Hands in the air
	{
		Q.ArmL = 155 + FMath::Sin(Age * 22) * 20; Q.ArmR = 155 - FMath::Sin(Age * 22) * 20;
		Q.ElbowL = Q.ElbowR = 15;
		Q.Spread = .4f;
	}
	Person->Pose(Q);
	Body->SetRelativeLocation(FVector(0, 0, -Low + FMath::Sin(Leap * PI) * 90 + (bRun ? FMath::Abs(FMath::Sin(Stride)) * 8 : 0)));
}

// ---------------------------------------------------------------- The house in the forest

AFarmFinale::AFarmFinale()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AFarmFinale::Setup(AFarmGameMode* InGame)
{
	Game = InGame;
	Fire = OnGround(GetWorld(), FireAt);
	House = OnGround(GetWorld(), HouseAt);
	// Make room: no tree grows through the roof
	for (TActorIterator<AFarmScatter> It(GetWorld()); It; ++It)
	{
		UHierarchicalInstancedStaticMeshComponent* I = It->Instances;
		TArray<int32> Away;
		for (int32 i = 0; i < I->GetInstanceCount(); ++i)
		{
			FTransform At;
			if (I->GetInstanceTransform(i, At, true) && FVector::Dist2D(At.GetLocation(), House) < 580) Away.Add(i);
		}
		if (Away.Num()) I->RemoveInstances(Away);
	}
	TArray<AActor*> InTheWay;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It) if (!It->ActorHasTag(TEXT("Ground")) && FVector::Dist2D(It->GetActorLocation(), House) < 580) InTheWay.Add(*It);
	for (AActor* A : InTheWay) A->Destroy();

	const FTransform Place(FRotator(0, HouseYaw, 0), House - FVector(0, 0, 8), FVector(HouseSize));
	auto Prop = [this](const TCHAR* Name, const FTransform& At)
	{
		const FString Path = FString::Printf(TEXT("/Game/FabImports/Medieval/%s.%s"), Name, Name);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh) return;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh);
		C->SetupAttachment(RootComponent);
		C->SetWorldTransform(At);
		C->SetCollisionProfileName(TEXT("BlockAll"));
		C->RegisterComponent();
	};
	Prop(TEXT("House_03_2"), Place);
	const FVector Loot = Place.TransformPosition(FVector(150, 300, 0));
	Prop(TEXT("Bag_01"), FTransform(FRotator(0, 20, 0), OnGround(GetWorld(), Loot), FVector(1.1f)));
	Prop(TEXT("Bag_03"), FTransform(FRotator(0, 130, 0), OnGround(GetWorld(), Loot + FVector(-20, 85, 0)), FVector(1.1f)));
	Prop(TEXT("Gold_bar"), FTransform(FRotator(0, 60, 0), OnGround(GetWorld(), Loot + FVector(-90, 30, 0)), FVector(.7f)));
	Chimney = Place.TransformPosition(FVector(150, -60, 320));

	for (int32 i = 0; i < 5; ++i)
	{
		const FVector Off = i ? FRotator(0, i * 90.f, 0).Vector() * 20 : FVector::ZeroVector;
		Flames.Add(AddGlow(this, RootComponent, TEXT("Cone"), Fire + Off + FVector(0, 0, i ? 42 : 58), i ? FVector(30, 30, 50) : FVector(44, 44, 84), i ? FLinearColor(4, .9f, .08f) : FLinearColor(5, 2.2f, .25f)));
	}
	auto Lamp = [this](const FVector& At, FLinearColor Color, float Power, float Reach)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetupAttachment(RootComponent);
		L->SetWorldLocation(At);
		L->SetIntensityUnits(ELightUnits::Unitless);
		L->SetIntensity(Power);
		L->SetLightColor(Color);
		L->SetAttenuationRadius(Reach);
		L->SetCastShadows(Lamps.IsEmpty()); // Only the fire throws shadows
		L->RegisterComponent();
		Lamps.Add(L);
	};
	Lamp(Fire + FVector(0, 0, 130), FLinearColor(1, .5f, .16f), 9000, 1700);
	Lamp(Place.TransformPosition(FVector(-115, 290, 130)), FLinearColor(1, .65f, .25f), 2500, 600);
	Lamp(Place.TransformPosition(FVector(105, 260, 130)), FLinearColor(1, .65f, .25f), 1800, 500);

	// The night sky
	FRandomStream Rand(21);
	for (int32 i = 0; i < 120; ++i)
	{
		const FVector Up = FRotator(Rand.FRandRange(14.f, 80.f), Rand.FRandRange(0.f, 360.f), 0).Vector();
		NightOnly.Add(AddGlow(this, RootComponent, TEXT("Sphere"), Fire + Up * 30000, FVector(Rand.FRandRange(60.f, 150.f)), FLinearColor(1.6f, 1.7f, 2.2f)));
	}
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent());
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It) Sky = It->GetLightComponent();
	for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It) Fog = It->GetComponent();
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (C->GetStaticMesh() && C->GetStaticMesh()->GetName() == TEXT("SM_SkySphere")) { Dome = C->CreateDynamicMaterialInstance(0); break; }
	}
	if (Sun) { SunPower = Sun->Intensity; SunColor = Sun->GetLightColor(); NightOnly.Add(AddGlow(this, RootComponent, TEXT("Sphere"), Fire - Sun->GetForwardVector() * 29000, FVector(2300), FLinearColor(1.8f, 1.8f, 1.5f))); }
	if (Sky) SkyPower = Sky->Intensity;
	if (Fog) FogColor = Fog->FogInscatteringLuminance;
	if (Dome) Dome->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Brightness")), DomePower);

	for (int32 i = 0; i < 3; ++i)
	{
		Robbers.Add(GetWorld()->SpawnActor<AFarmRobber>());
		Robbers.Last()->Init(i, Fire, House);
	}
	SetNight(0);

}

void AFarmFinale::SetNight(float Amount)
{
	Night = Amount;
	if (Sun)
	{
		Sun->SetIntensity(FMath::Lerp(SunPower, SunPower * .32f, Night));
		Sun->SetLightColor(FMath::Lerp(SunColor, FLinearColor(.45f, .6f, 1.f), Night));
	}
	if (Sky) Sky->SetIntensity(FMath::Lerp(SkyPower, SkyPower * 5.f, Night)); // The sky itself gets darker; this keeps the ground readable
	if (Fog) Fog->SetFogInscatteringColor(FMath::Lerp(FogColor, FLinearColor(.015f, .03f, .08f), Night));
	if (Dome) Dome->SetScalarParameterValue(TEXT("Brightness"), FMath::Lerp(DomePower, DomePower * .06f, Night));
	for (UStaticMeshComponent* C : NightOnly) C->SetVisibility(Night > .6f);
	for (UStaticMeshComponent* C : Flames) C->SetVisibility(Night > .3f || Phase == EPhase::Done);
	for (UPointLightComponent* L : Lamps) L->SetVisibility(Night > .3f);
}

void AFarmFinale::LookFrom(const FVector& At, const FVector& To, float Blend)
{
	if (!Camera)
	{
		Camera = GetWorld()->SpawnActor<ACameraActor>();
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(70);
	}
	Camera->SetActorLocationAndRotation(At, UKismetMathLibrary::FindLookAtRotation(At, To));
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetViewTargetWithBlend(Camera, Blend, VTBlend_Cubic);
}

void AFarmFinale::LookBack(float Blend)
{
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetViewTargetWithBlend(PC->GetPawn(), Blend, VTBlend_Cubic);
}

FString AFarmFinale::GoalText() const
{
	const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!P || Phase == EPhase::Done) return FString();
	if (Phase == EPhase::Locked) return Game->BandSize() < 4 ? FString(TEXT("★ 음악대 친구 넷 모으기")) : FString::Printf(TEXT("★ 장난 %d개 해내기  %d/%d"), PranksNeeded, FMath::Min(Game->GetChaos()->CountDone(), PranksNeeded), PranksNeeded);
	if (Phase == EPhase::Hunt || Phase == EPhase::Won)
	{
		int32 N = 0;
		for (const AFarmRobber* R : Robbers) N += R->IsBeaten();
		return FString::Printf(TEXT("★ 도둑 들이받아 쫓아내기  %d/3"), N);
	}
	const FVector D = Fire - P->GetActorLocation();
	const APlayerController* PC = Cast<APlayerController>(P->GetController());
	const float A = PC ? FRotator::NormalizeAxis(D.Rotation().Yaw - PC->GetControlRotation().Yaw) : 0;
	const TCHAR* Way = FMath::Abs(A) < 25 ? TEXT("앞쪽") : FMath::Abs(A) > 145 ? TEXT("뒤쪽") : A > 0 ? TEXT("오른쪽") : TEXT("왼쪽");
	if (Phase == EPhase::Sneak) return TEXT("★ 도둑들 놀래 주기");
	return FString::Printf(TEXT("★ 연기 나는 숲속 집으로 가기  %s %dm"), Way, FMath::RoundToInt(D.Size2D() / 100));
}

FString AFarmFinale::TitleText() const
{
	return FString::Printf(TEXT("그리고 넷은 숲속 집에서 오래오래 살았답니다.\n\n— 농장 음악대 —\n\n소동 %d     장난 %d / %d\n\n하지만 사고뭉치 음악대의 소동은 내일도 계속돼요!"), Game->GetChaos()->Score, Game->GetChaos()->CountDone(), Game->GetChaos()->Pranks.Num());
}

FString AFarmFinale::Hint(const AFarmPlayer* P) const
{
	const float Far = FVector::Dist2D(P->GetActorLocation(), Fire);
	if (Phase == EPhase::Locked && FVector::Dist2D(P->GetActorLocation(), House) < 900) return TEXT("수상한 집이에요. 낮에는 아무도 없는 것 같아요");
	if (Phase == EPhase::Ready && Far < 1500) return Game->IsTowerComplete() ? TEXT("E: 밤이 될 때까지 숨어서 기다리기") : TEXT("당나귀로 넷이 탑을 쌓으면 밤을 기다릴 수 있어요");
	if (Phase == EPhase::Sneak && Far < 1700) return Game->IsTowerComplete() ? TEXT("E: 다 같이 소리쳐서 놀래 주기!") : TEXT("넷이 탑을 쌓아야 무시무시해 보일 거예요");
	return FString();
}

bool AFarmFinale::Interact(AFarmPlayer* P)
{
	const float Far = FVector::Dist2D(P->GetActorLocation(), Fire);
	if (!Game->IsTowerComplete()) return false;
	if (Phase == EPhase::Ready && Far < 1500)
	{
		Go(EPhase::Dusk);
		NightGoal = 1;
		LookFrom(Fire + FVector(-720, 330, 300), Fire + FVector(420, 20, 110), 2.f);
		return true;
	}
	if (Phase == EPhase::Sneak && Far < 1700)
	{
		Game->GetChaos()->Shout(P);
		StartHunt();
		return true;
	}
	return false;
}

void AFarmFinale::StartHunt()
{
	Go(EPhase::Hunt);
	for (AFarmRobber* R : Robbers) R->Panic();
	Game->Sound(EFarmSound::Crash, .8f);
	Game->Toast(TEXT("도둑들: 으아악! 머리 넷 달린 괴물이다!!"));
}

void AFarmFinale::RobberHit(AFarmRobber* R, const FVector& Speed)
{
	if (Phase == EPhase::Sneak) StartHunt();
	const bool bOut = R->Hit(Speed);
	Game->GetEffects()->Bits(R->GetActorLocation() + FVector(0, 0, 40), 26, 13, FLinearColor(1.f, .72f, .08f), 430, TEXT("Sphere")); // Stolen coins
	int32 N = 0;
	for (const AFarmRobber* X : Robbers) N += X->IsBeaten();
	const TCHAR* Cries[] = { TEXT("졸개: 엄마야! 다시는 안 훔칠게요!"), TEXT("졸개: 걸음아 날 살려라!") };
	Game->Toast(!bOut ? TEXT("두목: 으윽! 이, 이 괴물이!") : R->bBoss ? TEXT("두목: 이 숲은 저주받았어! 도망쳐!") : Cries[N % 2]);
	if (N == Robbers.Num()) Go(EPhase::Won);
}

void AFarmFinale::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || !Game) return;
	Time += DeltaTime;
	if (Night != NightGoal) SetNight(FMath::FInterpConstantTo(Night, NightGoal, DeltaTime, .4f));
	const float Now = GetWorld()->GetTimeSeconds();
	for (int32 i = 0; i < Flames.Num(); ++i) Flames[i]->SetRelativeScale3D(FVector(i ? .3f : .44f, i ? .3f : .44f, (i ? .5f : .84f) * (1 + .22f * FMath::Sin(Now * (11 + i * 2.3f) + i))));
	Lamps[0]->SetIntensity(9000 * (1 + .1f * FMath::Sin(Now * 13) + .07f * FMath::Sin(Now * 21.7f)));
	if ((Phase == EPhase::Ready || Phase == EPhase::Done) && (Puff -= DeltaTime) <= 0)
	{
		Puff = .5f;
		Game->GetEffects()->Smoke(Chimney);
	}

	switch (Phase)
	{
	case EPhase::Locked:
		if (Game->GetChaos()->CountDone() < PranksNeeded || Game->BandSize() < 4 || Game->LocksInput() || Game->IsChased() || Game->IsTesting(TEXT("finale"))) break;
		Go(EPhase::Ready);
		Game->GetStory()->Say({ { TEXT("수탉"), TEXT("얘들아, 저기 봐! 풍차 언덕 아래 숲에서 연기가 나. 농장 물건을 훔쳐 가는 도둑들의 집이래!") },
			{ TEXT("고양이"), TEXT("도둑은 밤에만 모인다던데… 빈터에 숨어서 기다리면 되겠네.") },
			{ TEXT("당나귀"), TEXT("좋아! 우리 소동 실력을 제대로 보여 주자. 숲길을 따라가면 돼!") } });
		break;
	case EPhase::Dusk:
		if (Time > 2.2f) // Creeping closer
		{
			const float A = FMath::SmoothStep(2.2f, 9.f, Time);
			const FVector From = FMath::Lerp(Fire + FVector(-720, 330, 300), Fire + FVector(-300, 170, 185), A);
			Camera->SetActorLocationAndRotation(From, UKismetMathLibrary::FindLookAtRotation(From, FMath::Lerp(Fire + FVector(420, 20, 110), Fire + FVector(170, -40, 75), A)));
		}
		if (Time > 1.8f && Time - DeltaTime <= 1.8f) for (AFarmRobber* R : Robbers) R->Sit();
		if (Time > 3.2f && Time - DeltaTime <= 3.2f)
		{
			Game->GetStory()->Say({ { TEXT("두목"), TEXT("크하하! 오늘도 농장에서 한 자루 가득 훔쳤다!") }, { TEXT("졸개"), TEXT("그런데 두목… 이 숲에 머리 넷 달린 괴물이 산대요.") },
				{ TEXT("두목"), TEXT("괴물은 무슨! 그런 게 어디 있어!") }, { TEXT("당나귀"), TEXT("(쉿… 가까이 가서, 하나 둘 셋 하면 다 같이 소리치는 거야!)") } },
				[this] { Go(EPhase::Sneak); LookBack(1.f); });
		}
		break;
	case EPhase::Won:
		if (Time < 3.5f) break;
		Go(EPhase::Ending);
		P->GetCharacterMovement()->StopMovementImmediately();
		P->SetActorLocationAndRotation(Fire + FVector(-20, -260, GetAnimalSpec(P->GetKind()).HalfHeight + 5), FRotator(0, 165, 0), false, nullptr, ETeleportType::TeleportPhysics);
		LookFrom(Fire + FVector(-760, 240, 260), Fire + FVector(380, -60, 130), 1.5f);
		NightGoal = 0;
		Game->Sound(EFarmSound::Join);
		break;
	case EPhase::Ending:
		if (Time > 3 && Time - DeltaTime <= 3)
		{
			Game->GetEffects()->Confetti(P->GetActorLocation() + FVector(-60, 60, 160), 120);
			Game->Sound(EFarmSound::Clap);
			Game->GetStory()->Say({ { TEXT("개"), TEXT("멍! 다들 혼비백산해서 도망갔어. 다시는 못 오겠는걸!") }, { TEXT("고양이"), TEXT("그런데 이 집… 따뜻하고, 창문도 있고, 제법 마음에 들어.") },
				{ TEXT("수탉"), TEXT("그럼 우리가 살면 되지! 훔친 물건은 이웃들에게 돌려주고 말이야.") }, { TEXT("당나귀"), TEXT("브레멘까지 갈 필요도 없겠어. 여기가 우리 집이야!") } },
				[this] { Go(EPhase::Title); Game->GetChaos()->Score += 1000; Game->Sound(EFarmSound::Bell); });
		}
		break;
	case EPhase::Title:
		if (Time < 8) break;
		Go(EPhase::Done);
		SetNight(0);
		LookBack(1.5f);
		Game->Toast(TEXT("숲속 집은 이제 음악대의 집이에요. 소동은 계속할 수 있어요!"));
		break;
	default: break;
	}
}
