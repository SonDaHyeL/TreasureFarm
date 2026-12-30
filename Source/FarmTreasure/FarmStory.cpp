#include "FarmStory.h"
#include "FarmGame.h"
#include "FarmMusic.h"
#include "FarmEffects.h"
#include "FarmPerson.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "UnrealClient.h"

namespace
{
	const FVector StageAt(1050, -1000, 240), BellAt(1000, -300, 200), PastureAt(-2350, -3200, 0); // The farmyard is level, 200 high
	constexpr float ConcertSeconds = 24.f;
	const FVector PondHomes[] = { FVector(-2700, 5200, 0), FVector(-1400, 5300, 0), FVector(-2200, 6300, 0) };
	const FVector LambHomes[] = { FVector(-2100, -2900, 0), FVector(-2600, -3000, 0), FVector(-1900, -3300, 0) };
}

// ---------------------------------------------------------------- Neighbour

AFarmNeighbor::AFarmNeighbor()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	Bubble = CreateDefaultSubobject<USceneComponent>(TEXT("Bubble"));
	Bubble->SetupAttachment(RootComponent);
}

void AFarmNeighbor::Init(EQuest InQuest, const FVector& InFeet, float Yaw)
{
	Quest = InQuest;
	HomeFeet = InFeet;
	HomeYaw = Yaw;
	float Top = 190.f;
	if (IsHuman())
	{
		Person = NewObject<UFarmPerson>(this);
		Person->SetupAttachment(Body);
		Person->RegisterComponent();
		if (Quest == EQuest::Farmer)
		{
			Person->Dress(TArray<FFarmWear>{ { TEXT("Outwear_036"), FLinearColor(.8f, .22f, .3f) }, { TEXT("Pants_010"), FLinearColor(.75f, .45f, 1.f) }, { TEXT("Shoe_Sneakers_009"), FLinearColor(.25f, .13f, .07f) }, { TEXT("Hairstyle_male_012") }, { TEXT("Moustache_002") } });
			PutOnHat();
		}
		else Person->Dress(TArray<FFarmWear>{ { TEXT("T_Shirt_009") }, { TEXT("Pants_010") }, { TEXT("Shoe_Slippers_005") }, { TEXT("Hairstyle_male_010") }, { TEXT("Moustache_001") }, { TEXT("Glasses_004") } });
	}
	else
	{
		const EAnimal Kind = Quest == EQuest::Sheep ? EAnimal::Sheep : Quest == EQuest::Cow ? EAnimal::Cow : EAnimal::Duck;
		Visual = NewObject<UAnimalVisual>(this);
		Visual->SetupAttachment(Body);
		Visual->RegisterComponent();
		Visual->Setup(Kind);
		Visual->SetRelativeLocation(FVector::ZeroVector);
		Top = GetAnimalSpec(Kind).HalfHeight * 2.f;
	}
	// A small speech bubble until they have been heard.
	Bubble->SetRelativeLocation(FVector(0, 0, Top + 34));
	AddShape(this, Bubble, TEXT("Sphere"), FVector(0, 0, 0), FVector(26, 46, 30), FLinearColor::White);
	AddShape(this, Bubble, TEXT("Sphere"), FVector(0, 14, -18), FVector(9, 9, 9), FLinearColor::White);
	for (float X : { -12.f, 12.f }) for (float Y : { -11.f, 0.f, 11.f }) AddShape(this, Bubble, TEXT("Sphere"), FVector(X, Y, 0), FVector(6, 6, 6), FLinearColor(.05f, .05f, .05f));
	Fury = NewObject<USceneComponent>(this); // A red exclamation mark
	Fury->SetupAttachment(RootComponent);
	Fury->SetRelativeLocation(FVector(0, 0, Top + 25));
	Fury->RegisterComponent();
	AddShape(this, Fury, TEXT("Cone"), FVector(0, 0, 38), FVector(20, 20, 44), FLinearColor(.9f, .02f, .01f), FRotator(180, 0, 0));
	AddShape(this, Fury, TEXT("Sphere"), FVector(0, 0, 5), FVector(14), FLinearColor(.9f, .02f, .01f));
	Fury->SetVisibility(false, true);
	PlaceAt(InFeet, Yaw);
}

void AFarmNeighbor::PutOnHat()
{
	if (Person) Person->Wear({ TEXT("Hat_010") });
}

void AFarmNeighbor::PlaceAt(const FVector& InFeet, float Yaw)
{
	Feet = InFeet;
	SetActorLocationAndRotation(Feet, FRotator(0, Yaw, 0));
}

void AFarmNeighbor::Knock(const FVector& Speed)
{
	// Turns around the belly instead of the feet for as long as it lasts
	AddActorWorldOffset(FVector(0, 0, Middle()));
	Body->SetRelativeLocation(FVector(0, 0, -Middle()));
	Tumble.Start(Speed);
}

void AFarmNeighbor::CalmDown()
{
	if (Tumble.IsActive()) { Tumble = FTumble(); PlaceAt(OnGround(GetWorld(), GetActorLocation()), GetActorRotation().Yaw); }
	bChasing = false;
	Seen = 0;
	Moving = Hammering = 0;
	Patience = 12;
}

void AFarmNeighbor::Chase(const FString& Shout)
{
	AFarmGameMode* G = GetWorld()->GetAuthGameMode<AFarmGameMode>();
	bChasing = true;
	ChaseTime = Stuck = Hammering = 0;
	Rest = .5f;
	Seen = 0;
	G->Toast(Shout);
	G->GetChaos()->Noise(EFarmSound::Whistle, GetActorLocation());
}

void AFarmNeighbor::Witness(const FVector& At)
{
	if (bChasing || Patience > 0 || Tumble.IsActive() || FVector::Dist2D(At, Feet) > 2500) return;
	SeenLeft = 8;
	if (++Seen == 2) Startle();
	if (Seen >= 4) Chase(TEXT("농부: 내 농장을 다 부술 셈이냐! 거기 서!"));
}

bool AFarmNeighbor::StepTo(const FVector& Goal, float Speed, float DeltaTime)
{
	bool bFence = false;
	if (!StepAround(this, Feet, Side, Goal, Speed, DeltaTime, bFence)) return false;
	if (bFence && Vault <= 0) Vault = 1;
	Moving = Speed;
	return true;
}

void AFarmNeighbor::Work(AFarmGameMode* G, float DeltaTime)
{
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || G->LocksInput()) return;
	AFarmChaos* Chaos = G->GetChaos();
	Patience -= DeltaTime;
	if ((SeenLeft -= DeltaTime) < 0) Seen = 0;
	if ((Rest -= DeltaTime) > 0) return;
	if (bChasing)
	{
		ChaseTime += DeltaTime;
		const float Far = FVector::Dist2D(P->GetFeet(), Feet);
		Stuck = StepTo(P->GetFeet(), FMath::Min(720.f, 580 + ChaseTime * 8), DeltaTime) ? 0.f : Stuck + DeltaTime;
		const bool bWater = OnGround(GetWorld(), Feet, true).Z > OnGround(GetWorld(), Feet).Z + 45;
		if (Far < 125 && FMath::Abs(P->GetFeet().Z - Feet.Z) < 140 && !P->IsStunned())
		{
			CalmDown();
			Rest = 2;
			Chaos->Caught(P, Feet);
		}
		else if (Far > 2600 || ChaseTime > 24 || Stuck > 2 || bWater)
		{
			CalmDown();
			Rest = 2.5f; // Out of breath
			G->Toast(bWater ? TEXT("농부: 으악, 물은 질색이야! 이번만 봐준다!") : TEXT("농부: 헉, 헉… 발 한번 빠르구먼!"));
			Chaos->Add(50);
			Chaos->Did(EPrank::Escape);
		}
		return;
	}
	// Quiet again: mends the nearest gap in a fence, then goes home
	FFenceGap* Gap = nullptr;
	const float Now = GetWorld()->GetTimeSeconds();
	for (FFenceGap& X : Chaos->Gaps)
	{
		const FVector At = X.At.GetLocation();
		if (Now - X.Since < 12 || FVector::Dist2D(At, HomeFeet) > 6000 || FVector::Dist2D(At, P->GetActorLocation()) < 500) continue;
		if (!Gap || FVector::Dist2D(At, Feet) < FVector::Dist2D(Gap->At.GetLocation(), Feet)) Gap = &X;
	}
	const FVector Goal = Gap ? Gap->At.GetLocation() : HomeFeet;
	if (FVector::Dist2D(Goal, Feet) > (Gap ? 130 : 25))
	{
		Hammering = 0;
		Stuck = StepTo(Goal, 300, DeltaTime) ? 0.f : Stuck + DeltaTime;
		if (Stuck > 4) { Stuck = 0; if (Gap) Gap->Since = Now + 60; else PlaceAt(HomeFeet, HomeYaw); }
		return;
	}
	if (!Gap) { SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, HomeYaw, 0), DeltaTime, 4)); return; }
	SetActorRotation(FRotator(0, (Goal - Feet).Rotation().Yaw, 0));
	const float Before = Hammering;
	Hammering += DeltaTime;
	if (int32(Before / .45f) != int32(Hammering / .45f)) { Chaos->Noise(EFarmSound::Hammer, Feet, .8f); G->GetEffects()->Bits(Goal + FVector(0, 0, 70), 3, 6, FLinearColor(.55f, .32f, .13f), 160); }
	if (Hammering < 2) return;
	Hammering = 0;
	if (Gap->Many.IsValid()) Gap->Many->AddInstance(Gap->At, true);
	G->GetEffects()->Dust(Goal + FVector(0, 0, 40), 4, 45);
	Chaos->Gaps.RemoveAtSwap(int32(Gap - Chaos->Gaps.GetData()));
}

void AFarmNeighbor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	Bubble->SetVisibility(bWantsToTalk && !bChasing, true);
	Bubble->AddLocalRotation(FRotator(0, 40 * DeltaTime, 0));
	Fury->SetVisibility(bChasing, true);
	Fury->AddLocalRotation(FRotator(0, 200 * DeltaTime, 0));
	if (Tumble.IsActive())
	{
		if (Tumble.Tick(this, Middle(), IsHuman() ? 28.f : Middle() * .55f, DeltaTime))
		{
			PlaceAt(OnGround(GetWorld(), GetActorLocation()), IsHuman() ? GetActorRotation().Yaw : HomeYaw);
			Startle();
			const TCHAR* Farmer[] = { TEXT("농부: 야! 이 당나귀 녀석, 거기 서!"), TEXT("농부: 아이고 허리야… 오늘만 몇 번째야!"), TEXT("농부: 음악대가 아니라 사고뭉치대구먼!") };
			const TCHAR* Miller[] = { TEXT("풍차지기: 어이쿠! 바람인 줄 알았더니 당나귀잖아!"), TEXT("풍차지기: 내 허리가 풍차처럼 돌았네그려…") };
			if (AFarmGameMode* G = GetWorld()->GetAuthGameMode<AFarmGameMode>(); G && IsHuman())
			{
				if (Quest == EQuest::Farmer) Chase(Farmer[FMath::RandRange(0, 2)]);
				else G->Toast(Miller[FMath::RandRange(0, 1)]);
			}
		}
		return;
	}
	Moving = 0;
	if (AFarmGameMode* G = GetWorld()->GetAuthGameMode<AFarmGameMode>(); G && G->GetChaos() && IsHuman()) Work(G, DeltaTime); // The miller only ever walks home
	Vault = FMath::Max(0.f, Vault - DeltaTime * 2.2f);
	if (Person)
	{
		Stride += Moving * DeltaTime * .022f;
		UFarmPerson::FPose P = UFarmPerson::Walk(Stride, FMath::Min(48.f, Moving * .1f));
		if (bChasing) // Fists in the air
		{
			P.ArmL = 140 + FMath::Sin(Stride) * 24; P.ArmR = 140 - FMath::Sin(Stride) * 24;
			P.ElbowL = P.ElbowR = 35;
		}
		else if (Hammering > 0) { P.ArmR = 60 + 45 * FMath::Sin(Age * 14); P.ElbowR = 40; }
		else if (Moving <= 0) P.ArmL = 3 * FMath::Sin(Age * 1.7f);
		Person->Pose(P);
		Person->Look(bChasing ? UFarmPerson::EFace::Angry : Hop > 0 ? UFarmPerson::EFace::Happy : UFarmPerson::EFace::Usual);
	}
	Jump = FMath::Max(0.f, Jump - DeltaTime * 1.2f);
	Body->SetRelativeLocation(FVector(0, 0, FMath::Sin(Vault * PI) * 95 + Hop + FMath::Abs(FMath::Sin(Jump * PI * 3)) * 28 * Jump));
	if (Visual)
	{
		Visual->Animate(0.f, 300.f, DeltaTime);
		Visual->SetRelativeLocation(FVector::ZeroVector);
	}
	else Body->SetRelativeScale3D(FVector(1, 1, 1 + .008f * FMath::Sin(Age * 2.4f)));
}

// ---------------------------------------------------------------- Story

AFarmStory::AFarmStory()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AFarmStory::Setup(AFarmGameMode* InGame)
{
	Game = InGame;
	struct FSpot { EQuest Quest; FVector At; float Yaw; };
	for (const FSpot& S : { FSpot{ EQuest::Farmer, { 1150, 1550, 0 }, 200 }, FSpot{ EQuest::Miller, { 6600, -8600, 0 }, 200 }, FSpot{ EQuest::Sheep, { -2600, -2500, 0 }, 60 },
		FSpot{ EQuest::Cow, { -3000, -3400, 0 }, 50 }, FSpot{ EQuest::Duck, { -1700, 3850, 0 }, -60 } })
	{
		AFarmNeighbor* N = GetWorld()->SpawnActor<AFarmNeighbor>();
		N->Init(S.Quest, OnGround(GetWorld(), S.At), S.Yaw);
		Neighbors.Add(N);
	}
	auto Kid = [this](EAnimal Kind, float Size, FVector At)
	{
		At = OnGround(GetWorld(), At);
		AFarmBuddy* B = GetWorld()->SpawnActor<AFarmBuddy>(At, FRotator(0, FMath::FRandRange(0.f, 360.f), 0));
		B->Size = Size;
		B->bQuiet = true;
		B->Init(Kind, At);
		return B;
	};
	for (FVector At : { FVector(100, -9500, 0), FVector(2400, 12400, 0), FVector(-8700, 4000, 0) }) Lambs.Add(Kid(EAnimal::Sheep, .55f, At));
	for (FVector At : { FVector(3420, 300, 0), FVector(0, 3240, 0), FVector(7980, -8500, 0) }) Ducklings.Add(Kid(EAnimal::Duck, .55f, At));

	// Stage and bell in front of the barn
	const FLinearColor Wood(.42f, .22f, .08f), Dark(.2f, .09f, .03f), Gold(1.f, .6f, .05f), Red(.6f, .04f, .04f);
	AddShape(this, RootComponent, TEXT("Cube"), StageAt - FVector(0, 0, 20), FVector(360, 860, 40), Wood, FRotator::ZeroRotator, true);
	for (float Y : { -430.f, 430.f }) AddShape(this, RootComponent, TEXT("Cylinder"), StageAt + FVector(150, Y, 150), FVector(16, 16, 380), Dark);
	for (int32 i = 0; i < 12; ++i)
	{
		const float Y = -400.f + i * 73.f;
		AddShape(this, RootComponent, TEXT("Cone"), StageAt + FVector(150, Y, 305 - 46 * FMath::Sin((Y + 430) / 860 * PI)), FVector(4, 48, 46), i % 3 == 0 ? Red : i % 3 == 1 ? Gold : FLinearColor(.08f, .35f, .6f), FRotator(0, 0, 180));
	}
	// Instruments: double bass, drum, violin, trumpet
	const FVector Bass = StageAt + FVector(70, -330, 0), Drum = StageAt + FVector(-60, -110, 0), Violin = StageAt + FVector(70, 170, 0), Horn = StageAt + FVector(60, 350, 0);
	AddShape(this, RootComponent, TEXT("Sphere"), Bass + FVector(0, 0, 45), FVector(28, 64, 76), FLinearColor(.4f, .13f, .03f));
	AddShape(this, RootComponent, TEXT("Sphere"), Bass + FVector(0, 0, 88), FVector(26, 48, 54), FLinearColor(.4f, .13f, .03f));
	AddShape(this, RootComponent, TEXT("Cube"), Bass + FVector(-4, 0, 140), FVector(8, 9, 90), Dark);
	AddShape(this, RootComponent, TEXT("Cylinder"), Drum + FVector(0, 0, 18), FVector(58, 58, 36), Red);
	for (float Z : { 2.f, 36.f }) AddShape(this, RootComponent, TEXT("Cylinder"), Drum + FVector(0, 0, Z), FVector(62, 62, 5), FLinearColor(.9f, .85f, .7f));
	AddShape(this, RootComponent, TEXT("Sphere"), Violin + FVector(0, 0, 18), FVector(12, 26, 34), FLinearColor(.55f, .2f, .04f));
	AddShape(this, RootComponent, TEXT("Cube"), Violin + FVector(-2, 0, 48), FVector(4, 5, 36), Dark);
	AddShape(this, RootComponent, TEXT("Cylinder"), Horn + FVector(0, 0, 30), FVector(5, 5, 60), Gold, FRotator(65, 0, 0));
	AddShape(this, RootComponent, TEXT("Cone"), Horn + FVector(-24, 0, 42), FVector(26, 26, 24), Gold, FRotator(65, 0, 0));

	AddShape(this, RootComponent, TEXT("Cylinder"), BellAt + FVector(0, 90, 200), FVector(22, 22, 400), Dark, FRotator::ZeroRotator, true);
	AddShape(this, RootComponent, TEXT("Cube"), BellAt + FVector(0, 40, 392), FVector(18, 140, 18), Dark);
	BellRoot = NewObject<USceneComponent>(this);
	BellRoot->SetupAttachment(RootComponent);
	BellRoot->SetRelativeLocation(BellAt + FVector(0, 0, 385));
	BellRoot->RegisterComponent();
	AddShape(this, BellRoot, TEXT("Sphere"), FVector(0, 0, -34), FVector(62, 62, 66), Gold);
	AddShape(this, BellRoot, TEXT("Cylinder"), FVector(0, 0, -62), FVector(82, 82, 14), Gold);
	AddShape(this, BellRoot, TEXT("Sphere"), FVector(0, 0, -76), FVector(18, 18, 22), Dark);
	AddShape(this, BellRoot, TEXT("Cylinder"), FVector(0, 0, -105), FVector(4, 4, 60), FLinearColor(.7f, .6f, .4f));
}

int32 AFarmStory::Helped() const
{
	int32 N = 0;
	for (EAsk S : States) N += S == EAsk::Done;
	return N;
}

TArray<AFarmBuddy*> AFarmStory::FollowingKids() const
{
	TArray<AFarmBuddy*> Out;
	for (AFarmBuddy* L : Lambs) if (L->bJoined && !L->bHome) Out.Add(L);
	return Out;
}

void AFarmStory::Say(TArray<FSpeech> Lines, TFunction<void()> Done)
{
	Speech = MoveTemp(Lines);
	OnSpeechDone = MoveTemp(Done);
	Game->Sound(EFarmSound::Talk);
}

bool AFarmStory::Fulfilled(EQuest Quest) const
{
	auto AllHome = [](const TArray<TObjectPtr<AFarmBuddy>>& Kids) { for (const AFarmBuddy* K : Kids) if (!K->bHome) return false; return true; };
	switch (Quest)
	{
	case EQuest::Farmer: return Has(EItem::Key);
	case EQuest::Miller: return Has(EItem::Hat);
	case EQuest::Cow: return Has(EItem::Bell);
	case EQuest::Sheep: return AllHome(Lambs);
	default: return AllHome(Ducklings);
	}
}

void AFarmStory::Talk(AFarmNeighbor* Who)
{
	struct FScript { const TCHAR* Name; TArray<const TCHAR*> Ask, Remind, Thanks, After; };
	static const FScript Scripts[] = {
		{ TEXT("농부"),
			{ TEXT("아이고, 큰일이네. 밭일을 하다가 헛간 열쇠를 떨어뜨렸지 뭐냐."), TEXT("흙 속에 묻혔을 텐데… 냄새 잘 맡고 땅 잘 파는 친구가 있으면 좋으련만.") },
			{ TEXT("열쇠는 채소밭 어딘가에 묻혀 있을 게다. 급할 것 없으니 천천히 찾아보렴.") },
			{ TEXT("오, 내 열쇠! 정말 고맙구나. 헛간 문을 활짝 열어 두마."), TEXT("사실 저 무대, 젊었을 때 내가 아코디언을 켜던 곳이란다."), TEXT("언젠가 저기서 다시 음악이 울리면 좋겠구나.") },
			{ TEXT("헛간은 언제든 드나들렴. 공연을 열면 꼭 보러 가마!") } },
		{ TEXT("풍차지기"),
			{ TEXT("바람이 어찌나 센지, 내 밀짚모자가 휙 날아가 버렸어!"), TEXT("과수원 옆 급수탑 꼭대기에 걸린 것 같은데, 난 높은 데는 질색이라…") },
			{ TEXT("모자는 과수원 옆 급수탑 꼭대기에 있을 거야. 날개만 있다면 금방인데 말이지.") },
			{ TEXT("내 모자! 머리가 허전해서 혼났네."), TEXT("이건 비밀인데, 풍차는 바람이 아니라 노래를 들으면 더 잘 돈단다.") },
			{ TEXT("바람 좋은 날이야. 공연하기 딱 좋겠어.") } },
		{ TEXT("엄마 양"),
			{ TEXT("매애… 우리 아기 양 세 마리가 놀러 나가서 돌아오질 않아요."), TEXT("혹시 만나면 말을 걸어 주세요. 졸졸 따라올 거예요.") },
			{ TEXT("아기 양들은 숲속 공터랑 바위 언덕, 사과 과수원을 좋아해요. 찾으면 목장까지 데려와 주세요.") },
			{ TEXT("다 돌아왔네요! 고마워요, 정말 고마워요."), TEXT("밤마다 아이들에게 자장가를 불러 줘요. 여러분 음악도 들려주고 싶어요.") },
			{ TEXT("아이들이 벌써 공연 날만 기다려요.") } },
		{ TEXT("젖소"),
			{ TEXT("음머… 내 방울 못 봤니? 농부가 이사하면서 상자에 넣고 못을 박아 버렸어."), TEXT("무대 건너편 큰길 옆에 있는 나무 상자야. 누가 힘껏 걷어차 주면 좋을 텐데.") },
			{ TEXT("방울은 무대 건너편 큰길 옆 나무 상자 안에 있어.") },
			{ TEXT("딸랑! 그래, 이 소리야. 이제야 나답네."), TEXT("이 방울은 우리 할머니도 달았던 거란다. 걸을 때마다 할머니 노래가 들려.") },
			{ TEXT("딸랑딸랑. 박자는 내가 맞춰 줄게!") } },
		{ TEXT("엄마 오리"),
			{ TEXT("꽥! 새끼들이 숨바꼭질을 하자더니 너무 꼭꼭 숨었지 뭐예요."), TEXT("셋 다 커다란 것 뒤에 숨는 버릇이 있어요. 찾으면 말을 걸어 주세요.") },
			{ TEXT("새끼 오리 세 마리가 숨어 있어요. 사일로, 건초더미, 풍차… 큰 것 뒤를 살펴봐요.") },
			{ TEXT("모두 찾았군요! 숨바꼭질 대장이시네요, 꽥."), TEXT("저희 집안은 대대로 물 위에서 춤을 춰요. 다음엔 음악에 맞춰 출게요!") },
			{ TEXT("새끼들이 무대 위에 숨지 않게 잘 봐야겠어요, 꽥.") } },
	};
	const FScript& S = Scripts[static_cast<int32>(Who->Quest)];
	auto Lines = [&S](std::initializer_list<const TArray<const TCHAR*>*> Parts)
	{
		TArray<FSpeech> Out;
		for (const auto* P : Parts) for (const TCHAR* L : *P) Out.Add({ S.Name, L });
		return Out;
	};
	EAsk& Now = State(Who->Quest);
	if (Now == EAsk::Done) { Say(Lines({ &S.After })); return; }
	if (Fulfilled(Who->Quest))
	{
		// Favours can be solved before anyone asked.
		Now = EAsk::Done;
		Say(Lines({ &S.Thanks }), [this, Who]
		{
			Game->Sound(EFarmSound::Join);
			if (Who->Quest == EQuest::Farmer) Game->OpenBarn();
			if (Who->Quest == EQuest::Miller) Who->PutOnHat();
			Game->Toast(Helped() == 5 ? TEXT("모든 이웃과 친구가 됐어요!") : TEXT("이웃이 공연을 보러 오기로 했어요"));
		});
		Who->bWantsToTalk = false;
		return;
	}
	Say(Now == EAsk::New ? Lines({ &S.Ask }) : Lines({ &S.Remind }));
	Now = EAsk::Asked;
	Who->bWantsToTalk = false;
}

void AFarmStory::Recruited(EAnimal Kind)
{
	Game->Sound(EFarmSound::Join);
	TArray<FSpeech> Lines;
	if (Kind == EAnimal::Dog) Lines = { { TEXT("개"), TEXT("늙었다고 쫓겨났지만, 북이라면 아직 자신 있어.") }, { TEXT("개"), TEXT("음악대라고? 좋아, 킁킁… 재미있는 냄새가 나는걸!") } };
	else if (Kind == EAnimal::Cat) Lines = { { TEXT("고양이"), TEXT("밤마다 지붕에서 노래했더니 다들 시끄럽다지 뭐야.") }, { TEXT("고양이"), TEXT("바이올린은 내가 맡을게. 줄 다루는 건 고양이가 최고니까.") } };
	else Lines = { { TEXT("수탉"), TEXT("내 목소리 들어 봤어? 꼬끼오! 온 농장이 벌떡 일어난다고.") }, { TEXT("수탉"), TEXT("트럼펫 자리는 비워 둬. 당장 함께할게!") } };
	Game->GetMusic()->SetStem(Kind == EAnimal::Dog ? 2 : Kind == EAnimal::Cat ? 3 : 4, true);
	if (Game->BandSize() == 4) Lines.Add({ TEXT("당나귀"), TEXT("이제 넷이 다 모였어! 헛간 앞 무대 옆에 커다란 종이 있던데… 다 같이 올라타면 닿지 않을까?") });
	Say(Lines);
}

void AFarmStory::GotItem(EItem Item)
{
	Items[static_cast<int32>(Item)] = true;
	const EQuest Asker = Item == EItem::Key ? EQuest::Farmer : Item == EItem::Hat ? EQuest::Miller : EQuest::Cow;
	for (AFarmNeighbor* N : Neighbors) if (N->Quest == Asker) N->bWantsToTalk = true;
}

AFarmNeighbor* AFarmStory::NeighborNear(const AFarmPlayer* P) const
{
	for (AFarmNeighbor* N : Neighbors) if (!N->IsChasing() && !N->Tumble.IsActive() && FVector::Dist(P->GetFeet(), N->GetActorLocation()) < 260) return N;
	return nullptr;
}

AFarmBuddy* AFarmStory::KidNear(const AFarmPlayer* P) const
{
	for (const auto* Kids : { &Lambs, &Ducklings }) for (AFarmBuddy* K : *Kids)
	{
		if (!K->bJoined && FVector::Dist(P->GetActorLocation(), K->GetActorLocation()) < 230) return K;
	}
	return nullptr;
}

bool AFarmStory::NearBell(const AFarmPlayer* P) const { return FVector::Dist(P->GetFeet(), BellAt) < 280; }

bool AFarmStory::Interact(AFarmPlayer* P)
{
	if (IsTalking())
	{
		Speech.RemoveAt(0);
		if (IsTalking()) { Game->Sound(EFarmSound::Talk); return true; }
		TFunction<void()> Done = MoveTemp(OnSpeechDone);
		OnSpeechDone = nullptr;
		if (Done) Done();
		return true;
	}
	if (bConcert) { if (ConcertTime > 6.f && ConcertsPlayed > 0) EndConcert(); return true; }
	if (AFarmNeighbor* N = NeighborNear(P)) { Talk(N); return true; }
	if (AFarmBuddy* K = KidNear(P))
	{
		K->bJoined = true;
		const bool bLamb = K->Kind == EAnimal::Sheep;
		if (!bLamb) K->bGoingHome = true;
		Say({ bLamb ? FSpeech{ TEXT("아기 양"), TEXT("매애! 길을 잃었어요. 따라가도 돼요?") } : FSpeech{ TEXT("새끼 오리"), TEXT("꽥! 들켰다! 엄마한테 돌아갈게요!") } });
		return true;
	}
	if (NearBell(P))
	{
		if (Game->BandSize() == 4) StackUp(P);
		else Game->Toast(TEXT("종이 높고 무거워요. 친구 넷이 모이면 닿을지도 몰라요"));
		return true;
	}
	return false;
}

FString AFarmStory::Hint(const AFarmPlayer* P) const
{
	if (LocksInput()) return bConcert && ConcertTime > 6.f && ConcertsPlayed > 0 ? TEXT("E: 공연 마치기") : TEXT("");
	if (const AFarmNeighbor* N = NeighborNear(P))
	{
		const TCHAR* Names[] = { TEXT("농부"), TEXT("풍차지기"), TEXT("엄마 양"), TEXT("젖소"), TEXT("엄마 오리") };
		return FString::Printf(TEXT("E: %s에게 말 걸기"), Names[static_cast<int32>(N->Quest)]);
	}
	if (const AFarmBuddy* K = KidNear(P)) return K->Kind == EAnimal::Sheep ? TEXT("E: 아기 양에게 말 걸기") : TEXT("E: 찾았다!");
	if (NearBell(P)) return Game->IsTowerComplete() ? TEXT("E: 종을 울려 공연 시작하기") : Game->BandSize() == 4 ? TEXT("E: 동물 탑 쌓기") : TEXT("높이 매달린 커다란 종이 있어요");
	return FString();
}

void AFarmStory::StackUp(AFarmPlayer* P)
{
	if (Game->IsTowerComplete()) { BeginConcert(P); return; }
	const FVector Feet = P->GetFeet();
	if (P->GetKind() != EAnimal::Donkey)
	{
		if (!Game->SwitchTo(P, EAnimal::Donkey)) return;
		P->SetActorLocation(Feet + FVector(0, 0, GetAnimalSpec(EAnimal::Donkey).HalfHeight + 2));
	}
	Game->Toast(TEXT("영차! 다들 올라타!"));
}

void AFarmStory::BeginConcert(AFarmPlayer* P)
{
	bConcert = true;
	for (AFarmBuddy* B : Game->GetBuddies()) B->GetOff();
	ConcertTime = 0.f;
	for (AFarmNeighbor* N : Neighbors) N->CalmDown();
	BellSwing = 1.f;
	BeforeConcert = P->GetFeet();
	Game->Sound(EFarmSound::Bell);
	P->GetCharacterMovement()->DisableMovement();
	for (int32 s = 0; s < 5; ++s) Game->GetMusic()->SetStem(s, true);

	// Neighbours who were helped fill the seats, people at the ends so nobody's view is blocked.
	const float Seats[] = { -470, 390, -260, 570, 10 };
	for (AFarmNeighbor* N : Neighbors)
	{
		if (State(N->Quest) == EAsk::Done) N->PlaceAt(OnGround(GetWorld(), FVector(StageAt.X - 400, StageAt.Y + Seats[static_cast<int32>(N->Quest)], 0)), 0);
	}
	ConcertCamera = GetWorld()->SpawnActor<ACameraActor>();
	ConcertCamera->GetCameraComponent()->bConstrainAspectRatio = false;
	ConcertCamera->GetCameraComponent()->SetFieldOfView(70);
	ConcertCamera->SetActorLocationAndRotation(StageAt + FVector(-1300, 0, 360), FRotator(-11, 0, 0));
	if (APlayerController* PC = Cast<APlayerController>(P->GetController())) PC->SetViewTargetWithBlend(ConcertCamera, 1.2f);
	FRandomStream Rand(11);
	for (int32 i = 0; i < 90; ++i)
	{
		Confetti.Add(AddShape(this, RootComponent, TEXT("Cube"), StageAt + FVector(Rand.FRandRange(-650, 250), Rand.FRandRange(-650, 650), Rand.FRandRange(460, 1560)),
			FVector(9, 6, 1), FLinearColor::MakeFromHSV8(Rand.RandRange(0, 255), 210, 255), FRotator(Rand.FRandRange(0, 360), Rand.FRandRange(0, 360), 0)));
	}
	const int32 N = Helped();
	Game->Toast(N == 5 ? TEXT("온 농장이 모인 음악대의 공연!") : N > 0 ? TEXT("농장 음악대의 공연이 시작됐어요!") : TEXT("관객은 없지만, 우리끼리 신나는 첫 공연!"));
}

void AFarmStory::EndConcert()
{
	bConcert = false;
	++ConcertsPlayed;
	for (AFarmNeighbor* N : Neighbors) { N->Hop = 0; N->PlaceAt(N->HomeFeet, N->HomeYaw); }
	for (UStaticMeshComponent* C : Confetti) C->DestroyComponent();
	Confetti.Reset();
	if (AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		P->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		P->SetActorLocation(BeforeConcert + FVector(0, 0, P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5));
		if (APlayerController* PC = Cast<APlayerController>(P->GetController())) PC->SetViewTargetWithBlend(P, 1.f);
		int32 i = 0;
		for (AFarmBuddy* B : Game->GetBuddies()) B->PlaceAt(BeforeConcert + FVector(-120, -110 + 110 * i++, 0), P->GetActorRotation());
	}
	if (ConcertCamera) ConcertCamera->SetLifeSpan(2.f);
	ConcertCamera = nullptr;
	Game->Sound(EFarmSound::Clap);
	const int32 N = Helped();
	const TCHAR* Ending = N == 5 ? TEXT("온 농장이 함께 춤췄어. 우리가 찾던 곳은 처음부터 여기였나 봐.")
		: N > 0 ? TEXT("박수 소리 들었어? 다음엔 더 많은 이웃을 초대하고 싶어.") : TEXT("우리끼리도 좋았지만, 이웃들을 도와주면 보러 와 주지 않을까?");
	Say({ { TEXT("당나귀"), Ending }, { TEXT("당나귀"), TEXT("종을 울리면 언제든 또 공연할 수 있어. 자, 산책하러 가자!") } });
}

void AFarmStory::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || !Game) return;

	BellSwing = FMath::Max(0.f, BellSwing - DeltaTime * .25f);
	BellRoot->SetRelativeRotation(FRotator(FMath::Sin(BellSwing * 38.f) * 32.f * BellSwing, 0, 0));

	// Lambs who reached the pasture, and ducklings who were found, walk home on their own.
	for (int32 i = 0; i < Lambs.Num(); ++i)
	{
		AFarmBuddy* L = Lambs[i];
		if (L->bJoined && !L->bGoingHome && FVector::Dist2D(L->GetActorLocation(), PastureAt) < 780)
		{
			L->bGoingHome = L->bHome = true;
			Game->Sound(EFarmSound::Chime);
			if (Fulfilled(EQuest::Sheep)) for (AFarmNeighbor* N : Neighbors) if (N->Quest == EQuest::Sheep) N->bWantsToTalk = true;
		}
		if (L->bGoingHome) L->FollowTo(OnGround(GetWorld(), LambHomes[i]), DeltaTime);
	}
	for (int32 i = 0; i < Ducklings.Num(); ++i)
	{
		AFarmBuddy* D = Ducklings[i];
		if (D->bJoined && !D->bHome)
		{
			D->bHome = true;
			if (Fulfilled(EQuest::Duck)) for (AFarmNeighbor* N : Neighbors) if (N->Quest == EQuest::Duck) N->bWantsToTalk = true;
		}
		if (D->bGoingHome) D->FollowTo(OnGround(GetWorld(), PondHomes[i], true), DeltaTime);
	}

	if (bConcert)
	{
		ConcertTime += DeltaTime;
		const float Beat = Game->GetMusic()->Synth->Position > 0 ? Game->GetMusic()->GetBeat() : ConcertTime / FFarmSynth::BeatSeconds;
		auto HopAt = [Beat](float Offset, float Height) { return FMath::Abs(FMath::Sin((Beat + Offset) * PI)) * Height; };
		const FRotator Face(0, 180, 0);
		P->SetActorLocationAndRotation(StageAt + FVector(20, -250, GetAnimalSpec(P->GetKind()).HalfHeight + 2 + HopAt(0, 12)), Face);
		for (AFarmBuddy* B : Game->GetBuddies())
		{
			const float Y = B->Kind == EAnimal::Dog ? -110 : B->Kind == EAnimal::Cat ? 110 : 300;
			B->PlaceAt(StageAt + FVector(20, Y, HopAt(Y * .01f, 16)), Face);
		}
		for (AFarmNeighbor* N : Neighbors) if (State(N->Quest) == EAsk::Done) N->Hop = HopAt(.5f, 14);
		for (UStaticMeshComponent* C : Confetti)
		{
			C->AddRelativeLocation(FVector(0, FMath::Sin(ConcertTime * 2 + C->GetRelativeLocation().X) * 40 * DeltaTime, -130 * DeltaTime));
			C->AddLocalRotation(FRotator(160 * DeltaTime, 90 * DeltaTime, 0));
			if (C->GetRelativeLocation().Z < StageAt.Z - 35) C->AddRelativeLocation(FVector(0, 0, 1100));
		}
		if (ConcertCamera) ConcertCamera->SetActorLocation(StageAt + FVector(-1300 + ConcertTime * 9, FMath::Sin(ConcertTime * .25f) * 130, 360 - ConcertTime * 3));
		if (ConcertTime > ConcertSeconds) EndConcert();
	}
}

// ---------------------------------------------------------------- Self test: plays the whole story

void AFarmStory::TickTest(float DeltaTime)
{
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P) return;
	StepTime += DeltaTime;
	auto Next = [&] { ++Step; Sub = 0; StepTime = 0; };
	auto NextSub = [&] { ++Sub; StepTime = 0; };
	auto Check = [&](bool bOk, const FString& What) { Game->Check(bOk, What); };
	auto Shot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("SelfTest") / Name, true, false); };
	auto Put = [&](EAnimal K, FVector Feet) { P->GetCharacterMovement()->StopMovementImmediately(); return P->Become(K, OnGround(GetWorld(), Feet) + FVector(0, 0, 12)); };
	auto Walk = [&](const FVector& To) { P->AddMovementInput((To - P->GetActorLocation()).GetSafeNormal2D()); };
	auto Hear = [&] { int32 N = 0; while (IsTalking() && N < 20) { P->UseAbility(); ++N; } return N; };
	auto Who = [&](EQuest Q) { return Neighbors[static_cast<int32>(Q)].Get(); };
	auto Beside = [&](EQuest Q) { return Who(Q)->GetActorLocation() + FVector(150, 0, 0); };
	const bool bFirst = StepTime < DeltaTime * 1.5f;

	switch (Step)
	{
	case 0:
		if (StepTime < 4 || (!Game->GetMusic()->Synth->bReady && StepTime < 20)) break;
		Shot(TEXT("s1_farm.png"));
		{
			const FFarmSynth& S = *Game->GetMusic()->Synth;
			Check(S.bReady, TEXT("music is composed"));
			for (int32 i = 0; S.bReady && i < FFarmSynth::NumStems; ++i)
			{
				float Peak = 0; double Sum = 0;
				for (float V : S.Stems[i]) { Peak = FMath::Max(Peak, FMath::Abs(V)); Sum += V * V; }
				Check(Peak > .05f && Peak < .75f, FString::Printf(TEXT("stem %d is audible and does not clip (peak %.2f, rms %.3f)"), i, Peak, FMath::Sqrt(Sum / S.Stems[i].Num())));
			}
			for (int32 i = 0; S.bReady && i < static_cast<int32>(EFarmSound::Count); ++i)
			{
				float Peak = 0;
				for (float V : S.Sounds[i]) Peak = FMath::Max(Peak, FMath::Abs(V));
				Check(Peak > .04f && Peak < 1.f, FString::Printf(TEXT("effect %d is audible and does not clip (peak %.2f, %.2f s)"), i, Peak, S.Sounds[i].Num() / float(FFarmSynth::Rate)));
			}
			Check(S.Target[1] == 1.f && S.Target[2] == 0.f && S.Target[4] == 0.f, TEXT("tune starts with only the donkey's part"));
		}
		Check(!Game->IsBarnOpen(), TEXT("barn starts locked"));
		Check(Game->CountProps() > 900, FString::Printf(TEXT("%d pack props placed, %.0f fps"), Game->CountProps(), 1.f / FMath::Max(.001f, FApp::GetDeltaTime())));
		Check(Game->CountMissing() == 0, FString::Printf(TEXT("%d meshes missing from the map"), Game->CountMissing()));
		Next();
		break;
	case 1: // Everyone asks for something
		if (Sub == 5) { Next(); break; }
		if (bFirst) { Put(EAnimal::Donkey, Beside(static_cast<EQuest>(Sub))); break; }
		if (StepTime < .5f) break;
		if (!IsTalking())
		{
			P->UseAbility();
			Check(IsTalking() && LocksInput(), FString::Printf(TEXT("neighbour %d talks, movement waits"), Sub));
			break;
		}
		if (StepTime < 1.2f) break;
		if (Sub == 0 && StepTime - DeltaTime < 1.2f) Shot(TEXT("s2_talk.png"));
		if (StepTime < 1.6f) break;
		Hear();
		Check(!IsTalking() && States[Sub] == EAsk::Asked, FString::Printf(TEXT("neighbour %d asked a favour"), Sub));
		NextSub();
		break;
	case 2: // Band
		for (AFarmBuddy* B : Game->GetBuddies())
		{
			Put(EAnimal::Donkey, B->GetFeet() + FVector(-180, 0, 0));
			P->UseAbility();
			Check(B->bJoined && Hear() >= 2, GetAnimalSpec(B->Kind).Key + TEXT(" joins after a talk"));
		}
		Check(Game->GetMusic()->Synth->Target[2] == 1.f && Game->GetMusic()->Synth->Target[3] == 1.f && Game->GetMusic()->Synth->Target[4] == 1.f, TEXT("every friend added a part to the tune"));
		Next();
		break;
	case 3: case 4: // Key in the ground, bell in a crate
	{
		const EItem Item = Step == 3 ? EItem::Key : EItem::Bell;
		if (Has(Item)) { Check(true, Step == 3 ? TEXT("dog digs up the key") : TEXT("donkey kicks out the cow's bell")); Next(); break; }
		AFarmTreasure* T = Game->FindItem(Item);
		if (bFirst) { Put(Step == 3 ? EAnimal::Dog : EAnimal::Donkey, T->GetActorLocation() + FVector(-200, 0, 0)); P->UseAbility(); }
		if (StepTime > .5f) Walk(T->GetActorLocation());
		if (StepTime > 6) { Check(false, TEXT("item not collected")); GotItem(Item); }
		break;
	}
	case 5: // Hat on the water tower
	{
		if (Has(EItem::Hat)) { Check(true, TEXT("rooster fetches the hat")); Next(); break; }
		const FVector Goal = Game->FindItem(EItem::Hat)->GetActorLocation();
		if (bFirst) Put(EAnimal::Rooster, Goal * FVector(1, 1, 0) + FVector(-560, 0, 0));
		else if (StepTime > .5f)
		{
			if (P->GetVelocity().Z < 40 && P->GetActorLocation().Z < Goal.Z + 90) P->JumpOrFlap();
			if (P->GetActorLocation().Z > Goal.Z + 25) Walk(Goal);
		}
		if (StepTime > 12) { Check(false, TEXT("hat not reached")); GotItem(EItem::Hat); }
		break;
	}
	case 6: // Collect the lambs
		if (Sub == 3) { Check(FollowingKids().Num() == 3, TEXT("three lambs follow")); Put(EAnimal::Donkey, FVector(-2330, -900, 0)); Next(); break; }
		Put(EAnimal::Donkey, Lambs[Sub]->GetFeet() + FVector(-160, 0, 0));
		P->UseAbility();
		Hear();
		NextSub();
		break;
	case 7: // Lead them through the gate
		Walk(FVector(-2330, -3900, 0));
		if (StepTime > 4.3f && Sub == 0) { Shot(TEXT("s3_lambs.png")); Sub = 1; }
		if (Fulfilled(EQuest::Sheep)) { Check(true, FString::Printf(TEXT("lambs home after %.1f s"), StepTime)); Next(); }
		else if (StepTime > 14) { Check(false, TEXT("lambs did not get home")); Next(); }
		break;
	case 8: // Hide and seek
		if (bFirst) { TestFrame = GFrameCounter; TestClock = FPlatformTime::Seconds(); }
		if (Sub == 0) for (AFarmBuddy* D : Ducklings) { Put(EAnimal::Rooster, D->GetFeet() + FVector(0, 120, 0)); P->UseAbility(); Hear(); }
		if (StepTime < .5f) break;
		if (Sub == 0)
		{
			Check(Fulfilled(EQuest::Duck), TEXT("all ducklings found"));
			Put(EAnimal::Donkey, FVector(-2300, 3700, 0));
			P->GetController()->SetControlRotation(FRotator(-18, 80, 0));
			Sub = 1;
		}
		if (StepTime < 2) break;
		Shot(TEXT("s6_pond.png"));
		Check(true, FString::Printf(TEXT("pond view, average %.0f fps"), GFrameCounter > TestFrame ? (GFrameCounter - TestFrame) / FMath::Max(.001, FPlatformTime::Seconds() - TestClock) : 0.0));
		Next();
		break;
	case 9: // Thanks
		if (Sub == 5) { Check(Helped() == 5 && Game->IsBarnOpen(), TEXT("all five favours done, barn open")); Next(); break; }
		Put(EAnimal::Donkey, Beside(static_cast<EQuest>(Sub)));
		P->UseAbility();
		Hear();
		Check(States[Sub] == EAsk::Done, FString::Printf(TEXT("neighbour %d is happy"), Sub));
		NextSub();
		break;
	case 10: // Tower
		if (bFirst) { Put(EAnimal::Donkey, BellAt + FVector(-170, 0, 0)); P->GetController()->SetControlRotation(FRotator(-12, 40, 0)); }
		if (StepTime < 2.5f) break;
		{
			float Heights[3] = {};
			for (AFarmBuddy* B : Game->GetBuddies()) Heights[B->Kind == EAnimal::Dog ? 0 : B->Kind == EAnimal::Cat ? 1 : 2] = B->GetFeet().Z - 200; // Above the yard
			Check(Game->IsTowerComplete(), TEXT("tower forms at the bell"));
			Check(Heights[0] > 90 && Heights[1] > Heights[0] + 40 && Heights[2] > Heights[1] + 15, TEXT("dog, cat and rooster stand on each other"));
		}
		Shot(TEXT("s4_tower.png"));
		Next();
		break;
	case 11:
		if (StepTime < .5f) break;
		if (Sub == 0) { P->UseAbility(); Check(bConcert, TEXT("ringing the bell starts the concert")); Sub = 1; }
		if (Sub == 1 && StepTime > 5) { Shot(TEXT("s5_concert.png")); Sub = 2; }
		if (!bConcert)
		{
			Check(StepTime > ConcertSeconds - 1 && IsTalking(), TEXT("concert plays to the end"));
			Hear();
			Check(P->GetController()->GetViewTarget() == P && FVector::Dist2D(P->GetFeet(), BeforeConcert) < 50, TEXT("player gets control back at the bell"));
			Next();
		}
		else if (StepTime > ConcertSeconds + 5) { Check(false, TEXT("concert never ended")); Next(); }
		break;
	case 12: // Free roaming continues
		if (StepTime < 1.f) { BeforeConcert = P->GetActorLocation(); break; }
		Walk(P->GetActorLocation() + FVector(-1000, 0, 0));
		if (StepTime < 2.5f) break;
		Check(FVector::Dist2D(P->GetActorLocation(), BeforeConcert) > 200, TEXT("walking works after the concert"));
		Game->FinishTest();
		Next();
		break;
	default: break;
	}
}
