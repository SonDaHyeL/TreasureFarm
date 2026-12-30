#include "FarmGame.h"
#include "FarmPreview.h"
#include "FarmEffects.h"
#include "FarmFinale.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "InputKeyEventArgs.h"
#include "EngineUtils.h"
#include "UObject/UObjectIterator.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Styling/CoreStyle.h"
#include "UnrealClient.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogFarm, Log, All);

// ---------------------------------------------------------------- Treasure

AFarmTreasure::AFarmTreasure()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Gem = CreateDefaultSubobject<USceneComponent>(TEXT("Gem"));
	Gem->SetupAttachment(RootComponent);
}

void AFarmTreasure::Init(EHide InHide, const FString& InLabel, FLinearColor Color)
{
	Hide = InHide;
	Label = InLabel;
	Gem->SetRelativeLocation(FVector(0, 0, 60));
	AddShape(this, Gem, TEXT("Cone"), FVector(0, 0, 14), FVector(42, 42, 30), Color);
	AddShape(this, Gem, TEXT("Cone"), FVector(0, 0, -14), FVector(42, 42, 30), Color * .8f, FRotator(180, 0, 0));
	const FLinearColor Dirt(.16f, .07f, .025f), Wood(.42f, .2f, .06f), Dark(.2f, .09f, .03f);
	if (Hide == EHide::Buried)
	{
		Cover.Add(AddShape(this, RootComponent, TEXT("Sphere"), FVector::ZeroVector, FVector(190, 190, 70), Dirt));
		Cover.Add(AddShape(this, RootComponent, TEXT("Sphere"), FVector(50, 40, 0), FVector(100, 100, 55), Dirt * 1.3f));
	}
	else if (Hide == EHide::Crate)
	{
		Cover.Add(AddShape(this, RootComponent, TEXT("Cube"), FVector(0, 0, 75), FVector(150, 150, 150), Wood, FRotator::ZeroRotator, true));
		if (UStaticMeshComponent* Box = AddProp(this, RootComponent, TEXT("Box_01"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(1.5f)))
		{
			Cover[0]->SetVisibility(false); // Keeps blocking
			Cover.Add(Box);
		}
	}
	else if (Hide == EHide::Tree)
	{
		// Tangled in the branches, in plain sight.
		Cover.Add(AddShape(this, RootComponent, TEXT("Cylinder"), FVector(0, 0, 325), FVector(4, 4, 90), Dark));
	}
	bRevealed = Cover.IsEmpty();
	Gem->SetVisibility(bRevealed || Hide == EHide::Tree, true);
}

void AFarmTreasure::MakeItem(EItem InItem)
{
	Item = InItem;
	TArray<USceneComponent*> Old;
	Gem->GetChildrenComponents(false, Old);
	for (USceneComponent* C : Old) C->DestroyComponent();
	const FLinearColor Gold(1.f, .6f, .05f), Straw(.85f, .6f, .2f);
	if (Item == EItem::Key)
	{
		AddShape(this, Gem, TEXT("Cylinder"), FVector(0, 0, 20), FVector(34, 34, 6), Gold, FRotator(0, 0, 90));
		AddShape(this, Gem, TEXT("Cube"), FVector(0, 0, -12), FVector(6, 7, 46), Gold);
		for (float Z : { -18.f, -30.f }) AddShape(this, Gem, TEXT("Cube"), FVector(0, 9, Z), FVector(6, 16, 6), Gold);
	}
	else if (Item == EItem::Hat)
	{
		AddShape(this, Gem, TEXT("Cylinder"), FVector::ZeroVector, FVector(70, 70, 4), Straw);
		AddShape(this, Gem, TEXT("Sphere"), FVector(0, 0, 5), FVector(38, 38, 36), Straw);
		AddShape(this, Gem, TEXT("Cylinder"), FVector(0, 0, 5), FVector(41, 41, 6), FLinearColor(.5f, .05f, .03f));
	}
	else
	{
		AddShape(this, Gem, TEXT("Sphere"), FVector::ZeroVector, FVector(36, 36, 40), Gold);
		AddShape(this, Gem, TEXT("Cylinder"), FVector(0, 0, -16), FVector(46, 46, 7), Gold);
		AddShape(this, Gem, TEXT("Sphere"), FVector(0, 0, -24), FVector(11, 11, 13), FLinearColor(.1f, .06f, .03f));
	}
	Gem->SetVisibility(bRevealed, true);
}

void AFarmTreasure::Reveal()
{
	for (UStaticMeshComponent* C : Cover) C->DestroyComponent();
	Cover.Reset();
	bRevealed = true;
	Gem->SetVisibility(true, true);
}

void AFarmTreasure::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	Lift = FMath::FInterpTo(Lift, !bRevealed && Hide == EHide::Tree ? 205.f : 0.f, DeltaTime, 6.f);
	Gem->SetRelativeLocationAndRotation(FVector(0, 0, 60 + Lift + FMath::Sin(Age * 2.5f) * 10), FRotator(0, Age * 90, 0));
}

// ---------------------------------------------------------------- World

AFarmWorld::AFarmWorld()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AFarmWorld::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Blades) Blades->AddActorLocalRotation(FRotator(0, 0, 35 * DeltaTime));
}

void AFarmWorld::Build()
{
	// The map comes from Tools/build_map.py; only the parts that move or make a sound are handled here.
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("Blades"))) Blades = *It;
		if (It->ActorHasTag(TEXT("BarnDoor"))) BarnDoor.Add(*It);
		TInlineComponentArray<UStaticMeshComponent*> Meshes(*It);
		for (const UStaticMeshComponent* C : Meshes)
		{
			const UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(C);
			const int32 N = !C->GetStaticMesh() ? 0 : Many ? Many->GetInstanceCount() : 1;
			(N ? PropCount : MissingMeshes) += FMath::Max(1, N);
		}
	}

	struct FHerd { EAnimal Kind; FVector2D At; float Roam; int32 Count; };
	for (const FHerd& H : { FHerd{ EAnimal::Cow, { -2900, -3000 }, 350, 2 }, FHerd{ EAnimal::Sheep, { -2200, -3500 }, 450, 4 },
		FHerd{ EAnimal::Duck, { -2000, 5800 }, 650, 4 }, FHerd{ EAnimal::Hen, { 600, 2200 }, 330, 3 } })
	{
		for (int32 i = 0; i < H.Count; ++i)
		{
			const FVector At(H.At.X + FMath::FRandRange(-200.f, 200.f), H.At.Y + FMath::FRandRange(-200.f, 200.f), 0);
			GetWorld()->SpawnActor<AFarmCritter>(At, FRotator(0, FMath::FRandRange(0.f, 360.f), 0))->Init(H.Kind, H.Roam);
		}
	}
}

void AFarmWorld::OpenBarn()
{
	for (AActor* D : BarnDoor) D->Destroy();
	BarnDoor.Reset();
	bBarnOpen = true;
}

AFarmScatter::AFarmScatter()
{
	Instances = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Instances"));
	RootComponent = Instances;
	Instances->SetMobility(EComponentMobility::Static);
}

// ---------------------------------------------------------------- Game mode

AFarmGameMode::AFarmGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AFarmPlayer::StaticClass();
}

void AFarmGameMode::StartPlay()
{
	AFarmPreview::Start(GetWorld());
	Farm = GetWorld()->SpawnActor<AFarmWorld>();
	Farm->Build();
	Music = NewObject<UFarmMusic>(this);
	Music->Start(GetWorld());
	const FLinearColor Gold(1.f, .62f, .04f), Ruby(.95f, .03f, .1f), Sapphire(.05f, .25f, 1.f), Emerald(.02f, .8f, .25f);
	// Heights are found on the map itself: on the land, or for High on top of whatever stands there.
	AddTreasure(EHide::Open, { 2900, -1000, 0 }, TEXT("헛간의 황금 편자"), Gold);
	AddTreasure(EHide::Open, { -2700, -3800, 0 }, TEXT("양치기의 은방울"), Sapphire);
	AddTreasure(EHide::Open, { -2300, 5600, 0 }, TEXT("연못 섬의 푸른 진주"), Sapphire);
	AddTreasure(EHide::High, { 3100, 300, 0 }, TEXT("사일로 꼭대기의 루비"), Ruby);
	AddTreasure(EHide::High, { 7500, -8190, 0 }, TEXT("풍차 난간의 에메랄드"), Emerald);
	AddTreasure(EHide::High, { 0, 2800, 0 }, TEXT("건초더미 위 황금 달걀"), Gold);
	AddTreasure(EHide::Buried, { 3700, 3390, 0 }, TEXT("밭에 묻힌 옛날 동전"), Gold);
	AddTreasure(EHide::Buried, { 1000, 14650, 0 }, TEXT("돌문 밑의 보물 상자"), Emerald);
	AddTreasure(EHide::Buried, { -100, -10350, 0 }, TEXT("숲속 공터의 전설의 송로버섯"), Ruby);
	AddTreasure(EHide::Crate, { 2500, -1900, 0 }, TEXT("상자 속 왕관"), Gold);
	AddTreasure(EHide::Crate, { 7000, -9100, 0 }, TEXT("풍차지기의 회중시계"), Sapphire);
	AddTreasure(EHide::Crate, { 8800, 1800, 0 }, TEXT("폭포에 떠내려온 루비 목걸이"), Ruby);
	AddTreasure(EHide::Tree, { 10840, 6800, 0 }, TEXT("전망대 소나무의 은반지"), Sapphire);
	AddTreasure(EHide::Tree, { -7760, 4700, 0 }, TEXT("사과나무에 걸린 금목걸이"), Gold);
	AddTreasure(EHide::Tree, { -7950, -3400, 0 }, TEXT("바람이 데려온 초록 브로치"), Emerald);
	Total = Treasures.Num();
	// Things the neighbours are missing
	AddTreasure(EHide::Buried, { 1900, 1650, 0 }, TEXT("헛간 열쇠"), Gold)->MakeItem(EItem::Key);
	AddTreasure(EHide::High, { -5000, 3800, 0 }, TEXT("풍차지기의 밀짚모자"), Gold)->MakeItem(EItem::Hat);
	AddTreasure(EHide::Crate, { -1200, 700, 0 }, TEXT("젖소의 방울"), Gold)->MakeItem(EItem::Bell);
	Effects = GetWorld()->SpawnActor<AFarmEffects>();
	Chaos = GetWorld()->SpawnActor<AFarmChaos>();
	Chaos->Setup(this);
	Story = GetWorld()->SpawnActor<AFarmStory>();
	Story->Setup(this);
	Finale = GetWorld()->SpawnActor<AFarmFinale>();
	Finale->Setup(this);
	struct FMeet { EAnimal Kind; FVector At; float Yaw; };
	for (const FMeet& M : { FMeet{ EAnimal::Dog, { 3700, -2700, 0 }, 160 }, FMeet{ EAnimal::Cat, { -6400, -300, 0 }, 200 }, FMeet{ EAnimal::Rooster, { 700, 1400, 0 }, 210 } })
	{
		const FVector At = OnGround(GetWorld(), M.At);
		AFarmBuddy* B = GetWorld()->SpawnActor<AFarmBuddy>(At, FRotator(0, M.Yaw, 0));
		B->Init(M.Kind, At);
		Buddies.Add(B);
	}

	Super::StartPlay();
	if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) P->SetActorLocation(OnGround(GetWorld(), FVector(-11000, 0, 0)) + FVector(0, 0, 100)); // On the southern hill, with the whole farm in view
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
	BuildHud();
	Toast(TEXT("당나귀는 음악대를 꿈꿔요. 농장을 거닐며 함께할 친구를 만나 보세요"));
	FParse::Value(FCommandLine::Get(), TEXT("FarmSelfTest="), SelfTest);
}

void AFarmGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Music) Music->Stop();
	if (Hud && GetWorld()->GetGameViewport()) GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Hud.ToSharedRef());
	Hud.Reset();
	Super::EndPlay(Reason);
}

void AFarmGameMode::Witness(const FVector& At) { if (Story) Story->GetNeighbor(EQuest::Farmer)->Witness(At); }

FString AFarmGameMode::PrankText() const
{
	FString Out = Finale ? Finale->GoalText() : FString();
	if (!Out.IsEmpty()) Out += TEXT("\n");
	Out += FString::Printf(TEXT("장난 목록 %d / %d"), Chaos->CountDone(), Chaos->Pranks.Num());
	int32 Shown = 0;
	for (const FPrank& P : Chaos->Pranks)
	{
		if (!bFullList && (P.IsDone() || Shown == 3)) continue;
		++Shown;
		Out += P.IsDone() ? FString::Printf(TEXT("\n[성공] %s"), P.Text) : P.Need > 1 ? FString::Printf(TEXT("\n-  %s  %d/%d"), P.Text, P.Have, P.Need) : FString::Printf(TEXT("\n-  %s"), P.Text);
	}
	return Out;
}

void AFarmGameMode::Sound(EFarmSound S, float Volume, float Rate)
{
	if (S == EFarmSound::Talk) Click(TEXT("soft_pop"));
	else Music->Play(S, Volume, Rate);
}

void AFarmGameMode::Click(const TCHAR* Name)
{
	const FString Asset = FString::Printf(TEXT("cozyui_%s_01"), Name);
	UGameplayStatics::PlaySound2D(this, LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/FabImports/UISounds/%s.%s"), *Asset, *Asset), nullptr, LOAD_NoWarn | LOAD_Quiet), .8f);
}

bool AFarmGameMode::LocksInput() const { return (Story && Story->LocksInput()) || (Finale && Finale->LocksInput()); }

void AFarmGameMode::Toast(const FString& Text) { ToastText = Text; ToastLeft = 3.5f; }

void AFarmGameMode::AskToQuit()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - QuitAsked < 3.f) UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
	QuitAsked = Now;
	Toast(TEXT("그만하려면 Esc 를 한 번 더 누르세요"));
}

AFarmTreasure* AFarmGameMode::FindItem(EItem Item) const
{
	for (AFarmTreasure* T : Treasures) if (T->Item == Item) return T;
	return nullptr;
}

AFarmTreasure* AFarmGameMode::AddTreasure(EHide Hide, FVector At, const TCHAR* Label, FLinearColor Color)
{
	At = OnGround(GetWorld(), At);
	FHitResult Roof; // A ball rather than a line, which would slip through the gaps between the straw bales
	if (Hide == EHide::High && GetWorld()->SweepSingleByChannel(Roof, At + FVector(0, 0, 3000), At, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(20))) At.Z = Roof.ImpactPoint.Z;
	AFarmTreasure* T = GetWorld()->SpawnActor<AFarmTreasure>(At, FRotator::ZeroRotator);
	T->Init(Hide, Label, Color);
	Treasures.Add(T);
	return T;
}

AFarmTreasure* AFarmGameMode::Nearest(const FVector& From, TFunctionRef<bool(const AFarmTreasure*)> Match) const
{
	AFarmTreasure* Best = nullptr;
	for (AFarmTreasure* T : Treasures)
	{
		if (Match(T) && (!Best || FVector::DistSquared(From, T->GetActorLocation()) < FVector::DistSquared(From, Best->GetActorLocation()))) Best = T;
	}
	return Best;
}

void AFarmGameMode::Collect(AFarmTreasure* T)
{
	Sound(EFarmSound::Chime);
	if (T->Item == EItem::None) ++Found;
	else Story->GotItem(T->Item);
	Toast(T->Item == EItem::None && Found == Total ? FString(TEXT("숨은 보물을 모두 찾았어요!")) : FString::Printf(TEXT("%s 발견!"), *T->Label));
	Treasures.Remove(T);
	T->Destroy();
}

int32 AFarmGameMode::BandSize() const
{
	int32 N = 1;
	for (const AFarmBuddy* B : Buddies) N += B->bJoined;
	return N;
}

AFarmTreasure* AFarmGameMode::AbilityTarget(const AFarmPlayer* P) const
{
	// Friends in the tower lend a paw
	auto Here = [&](EAnimal K) { return P->GetKind() == K || Buddies.ContainsByPredicate([K](const AFarmBuddy* B) { return B->Kind == K && B->IsRiding(); }); };
	const bool bDonkey = Here(EAnimal::Donkey), bDog = Here(EAnimal::Dog), bCat = Here(EAnimal::Cat);
	AFarmTreasure* T = Nearest(P->GetActorLocation(), [=](const AFarmTreasure* X) { return !X->bRevealed && (X->Hide == EHide::Crate ? bDonkey : X->Hide == EHide::Buried ? bDog : X->Hide == EHide::Tree && bCat); });
	return T && FVector::Dist2D(P->GetActorLocation(), T->GetActorLocation()) < 260 ? T : nullptr;
}

bool AFarmGameMode::IsTowerComplete() const
{
	const AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	int32 N = 0;
	for (const AFarmBuddy* B : Buddies) N += B->IsRiding();
	return P && P->GetKind() == EAnimal::Donkey && N == 3;
}

AFarmBuddy* AFarmGameMode::BuddyToMeet(const AFarmPlayer* P) const
{
	for (AFarmBuddy* B : Buddies) if (!B->bJoined && FVector::Dist(P->GetActorLocation(), B->GetActorLocation()) < 300) return B;
	return nullptr;
}

AFarmBuddy* AFarmGameMode::BuddyInView(const AFarmPlayer* P) const
{
	const APlayerController* PC = Cast<APlayerController>(P->GetController());
	if (!PC) return nullptr;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	AFarmBuddy* Best = nullptr;
	float BestDot = .97f;
	for (AFarmBuddy* B : Buddies)
	{
		// Compared on the ground plane, so the camera's downward tilt does not matter.
		const float Dot = (B->GetActorLocation() - Eye).GetSafeNormal2D() | Look.Vector().GetSafeNormal2D();
		if (B->bJoined && !B->IsMounting() && !B->Tumble.IsActive() && Dot > BestDot && FVector::Dist(P->GetActorLocation(), B->GetActorLocation()) < 600) { Best = B; BestDot = Dot; }
	}
	return Best;
}

bool AFarmGameMode::SwitchTo(AFarmPlayer* P, EAnimal Kind)
{
	if (P->GetKind() == Kind) return false;
	const TObjectPtr<AFarmBuddy>* Found_ = Buddies.FindByPredicate([Kind](const AFarmBuddy* B) { return B->Kind == Kind && B->bJoined; });
	if (!Found_) { Toast(TEXT("아직 만나지 못한 친구예요")); return false; }
	AFarmBuddy* B = *Found_;
	const EAnimal OldKind = P->GetKind();
	const FVector OldFeet = P->GetFeet();
	const FRotator OldFacing = P->GetActorRotation(), NewFacing(0, B->GetActorRotation().Yaw, 0);
	const bool bLeap = B->IsRiding();
	B->Tumble = FTumble();
	if (!P->Become(Kind, B->GetActorLocation() - FVector(0, 0, GetAnimalSpec(Kind).HalfHeight)))
	{
		Toast(TEXT("그 친구가 좁은 곳에 있어요. 조금 움직인 뒤 다시 해 보세요"));
		return false;
	}
	P->SetActorRotation(NewFacing);
	B->Init(OldKind, OldFeet);
	B->SetActorRotation(OldFacing);
	if (bLeap) P->LaunchCharacter(NewFacing.Vector() * 420 + FVector(0, 0, 320), true, true); // Off the donkey's back
	Trail = { P->GetFeet() };
	Click(TEXT("wood_click"));
	return true;
}

void AFarmGameMode::LeadBand(AFarmPlayer* P, float DeltaTime)
{
	constexpr float Spacing = 25.f, Gap = 150.f;
	const FVector Here = P->GetFeet();
	if (Story->InConcert()) { Trail = { Here }; return; }
	// Evenly spaced footprints, so the line stays as tight when the frame rate drops
	if (Trail.IsEmpty() || FVector::Dist2D(Trail.Last(), Here) > 1000) Trail.Add(Here);
	for (float Left; (Left = FVector::Dist2D(Trail.Last(), Here)) > Spacing;) Trail.Add(FMath::Lerp(FVector(Trail.Last()), Here, Spacing / Left));
	if (Trail.Num() > 80) Trail.RemoveAt(0, Trail.Num() - 80);

	int32 Place = 0;
	TArray<AFarmBuddy*> Line;
	P->Riders = 0;
	if (P->GetKind() == EAnimal::Donkey)
	{
		// The donkey carries everybody: a tower that sways when it starts, stops and turns
		const FVector2D Going(P->GetVelocity());
		const FVector2D Pull = ((Going - LastPace) / FMath::Max(DeltaTime, .001f)).GetClampedToMaxSize(3500);
		LastPace = Going;
		const float Dt = FMath::Min(DeltaTime, .033f);
		LeanSpeed += (Lean * -70.f - LeanSpeed * 7.f - Pull * .35f) * Dt;
		Lean = (Lean + LeanSpeed * Dt).GetClampedToMaxSize(24);
		float Height = 100.f;
		bool bReady = true; // Whoever goes below must be up first
		int32 Seat = 0;
		for (EAnimal Kind : { EAnimal::Dog, EAnimal::Cat, EAnimal::Rooster })
		{
			const TObjectPtr<AFarmBuddy>* Who = Buddies.FindByPredicate([Kind](const AFarmBuddy* B) { return B->Kind == Kind && B->bJoined; });
			if (!Who) continue;
			AFarmBuddy* B = *Who;
			++Seat;
			const float Bounce = FMath::Abs(FMath::Sin(GetWorld()->GetTimeSeconds() * 9 + Seat * .5f)) * FMath::Min(Going.Size() / 900, 1.) * 5 * Seat;
			const FVector Spot = Here + FVector(Lean * Seat, Height + Bounce) - P->GetActorForwardVector() * 8;
			Height += Kind == EAnimal::Dog ? 58.f : 28.f;
			if (B->Tumble.IsActive()) { bReady = false; continue; }
			const float Far = FVector::Dist2D(B->GetActorLocation(), Here);
			if (B->IsMounting() || (bReady && Far < 420 && FMath::Abs(B->GetFeet().Z - Here.Z) < 300)) B->RideAt(Spot, P->GetActorRotation() + FRotator(-Lean.X * .2f, 0, Lean.Y * .2f), DeltaTime);
			else if (Far > 3000) B->PlaceAt(OnGround(GetWorld(), Here - P->GetActorForwardVector() * 350), P->GetActorRotation()); // Nobody gets lost in the hills
			else B->FollowTo(OnGround(GetWorld(), Here), DeltaTime);
			bReady &= B->IsRiding();
			P->Riders += B->IsRiding();
		}
	}
	else for (AFarmBuddy* B : Buddies)
	{
		B->GetOff();
		if (B->bJoined && !B->Tumble.IsActive()) Line.Add(B);
	}
	Line.Append(Story->FollowingKids());
	for (AFarmBuddy* B : Line)
	{
		++Place;
		const int32 Index = Trail.Num() - 1 - FMath::RoundToInt(Place * Gap / Spacing);
		// Just after a change of lead the trail is short; nobody needs to move until the leader walks off.
		FVector Spot = Index >= 0 ? Trail[Index] : FVector::Dist2D(B->GetActorLocation(), Here) > 500 ? Trail[0] : B->GetActorLocation();
		FHitResult Hit;
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(P);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Spot + FVector(0, 0, 40), Spot - FVector(0, 0, 2000), ECC_Visibility, Query)) Spot = Hit.ImpactPoint;
		if (FVector::Dist(B->GetActorLocation(), Here) > 3500 && FVector::Dist(Trail[0], Here) < 2500) B->PlaceAt(Trail[0], B->GetActorRotation()); // Nobody gets lost in the hills
		else B->FollowTo(Spot, DeltaTime);
	}
}

void AFarmGameMode::UseAbility(AFarmPlayer* P)
{
	const FVector L = P->GetActorLocation();
	if (Story->LocksInput()) { Story->Interact(P); return; }
	if (Finale->LocksInput()) return;
	if (AFarmBuddy* B = BuddyToMeet(P))
	{
		B->Join();
		Call(GetWorld(), B->Kind, B->GetActorLocation(), .8f);
		Story->Recruited(B->Kind);
		return;
	}
	if (Finale->Interact(P) || Story->Interact(P)) return;
	if (AFarmTreasure* T = AbilityTarget(P))
	{
		if (T->Hide == EHide::Tree && P->GetKind() == EAnimal::Cat) P->LaunchCharacter(FVector(0, 0, 700), true, true);
		Sound(T->Hide == EHide::Buried ? EFarmSound::Dig : EFarmSound::Kick);
		T->Reveal();
		return;
	}
	if (AFarmBuddy* B = BuddyInView(P)) { SwitchTo(P, B->Kind); return; }

	switch (P->GetKind())
	{
	case EAnimal::Donkey: Chaos->Shout(P); break;
	case EAnimal::Cat: Call(GetWorld(), EAnimal::Cat, L, .9f); Toast(TEXT("야옹. 타고 오를 만한 나무가 없어요")); break;
	case EAnimal::Dog:
		Call(GetWorld(), EAnimal::Dog, L, .7f);
		if (AFarmTreasure* T = Nearest(L, [](const AFarmTreasure*) { return true; }))
		{
			const FVector D = T->GetActorLocation() - L;
			const float A = FRotator::NormalizeAxis(D.Rotation().Yaw - P->GetControlRotation().Yaw);
			const TCHAR* Way = FMath::Abs(A) < 25 ? TEXT("앞쪽") : FMath::Abs(A) > 155 ? TEXT("뒤쪽") :
				A > 0 ? (A < 65 ? TEXT("오른쪽 앞") : A < 115 ? TEXT("오른쪽") : TEXT("오른쪽 뒤")) : (A > -65 ? TEXT("왼쪽 앞") : A > -115 ? TEXT("왼쪽") : TEXT("왼쪽 뒤"));
			const TCHAR* Where = T->Hide == EHide::High ? TEXT(" 높은 곳") : T->bRevealed ? TEXT("") : T->Hide == EHide::Buried ? TEXT(" 땅속") : T->Hide == EHide::Crate ? TEXT(" 상자 속") : TEXT(" 나무 위");
			Toast(FString::Printf(TEXT("킁킁… %s %d미터,%s에서 보물 냄새가 나요!"), Way, FMath::RoundToInt(D.Size2D() / 100), Where));
		}
		break;
	case EAnimal::Rooster:
		for (TActorIterator<AFarmCritter> It(GetWorld()); It; ++It) if (FVector::Dist2D(It->GetActorLocation(), L) < 1200) It->CallTo(L);
		Call(GetWorld(), EAnimal::Rooster, L);
		Toast(TEXT("꼬끼오! 근처 동물들이 모여들어요"));
		break;
	default: break;
	}
}

FString AFarmGameMode::Hint() const
{
	const AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P) return FString();
	if (Story->LocksInput()) return Story->Hint(P);
	if (Finale->LocksInput()) return FString();
	if (const AFarmBuddy* B = BuddyToMeet(P)) return FString::Printf(TEXT("E: %s에게 말 걸기"), *GetAnimalSpec(B->Kind).Label);
	if (const FString S = Finale->Hint(P); !S.IsEmpty()) return S;
	if (const FString S = Story->Hint(P); !S.IsEmpty()) return S;
	if (const AFarmTreasure* T = AbilityTarget(P)) return T->Hide == EHide::Crate ? TEXT("E: 뒷발차기") : T->Hide == EHide::Buried ? TEXT("E: 파헤치기") : TEXT("E: 나무 타기");
	const FVector L = P->GetActorLocation();
	const AFarmTreasure* T = Nearest(L, [](const AFarmTreasure*) { return true; });
	if (T && FVector::Dist2D(L, T->GetActorLocation()) < 420)
	{
		if (T->Hide == EHide::High && P->GetKind() != EAnimal::Rooster && T->GetActorLocation().Z > L.Z + 150) return TEXT("너무 높아요. 날개가 있다면 좋을 텐데…");
		if (!T->bRevealed && T->Hide == EHide::Buried && P->GetKind() != EAnimal::Dog) return TEXT("수상한 흙더미… 땅을 잘 파는 친구가 있을까요?");
		if (!T->bRevealed && T->Hide == EHide::Crate && P->GetKind() != EAnimal::Donkey) return TEXT("튼튼한 나무 상자… 힘센 뒷발이 필요해요");
		if (!T->bRevealed && T->Hide == EHide::Tree && P->GetKind() != EAnimal::Cat) return TEXT("가지에 뭔가 걸렸어요. 나무를 잘 타는 친구라면…");
	}
	if (const AFarmBuddy* B = BuddyInView(P)) return FString::Printf(TEXT("E: %s 조종하기"), *GetAnimalSpec(B->Kind).Label);
	return FString();
}

void AFarmGameMode::BuildHud()
{
	UGameViewportClient* View = GetWorld()->GetGameViewport();
	if (!View) return;
	TWeakObjectPtr<AFarmGameMode> G(this);
	auto Panel = [](TAttribute<FText> Text, int32 Size, FLinearColor Color, TAttribute<EVisibility> Vis = EVisibility::HitTestInvisible)
	{
		return SNew(SBorder).Visibility(Vis).Padding(FMargin(18, 10))
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.02f, .05f, .02f, .62f))
			[ SNew(STextBlock).Text(Text).Font(FCoreStyle::GetDefaultFontStyle("Bold", Size)).ColorAndOpacity(Color).Justification(ETextJustify::Center) ];
	};
	auto Dynamic = [G](TFunction<FString(const AFarmGameMode&)> F) { return TAttribute<FText>::CreateLambda([G, F] { return G.IsValid() ? FText::FromString(F(*G)) : FText::GetEmpty(); }); };
	auto ShowIf = [G](TFunction<bool(const AFarmGameMode&)> F) { return TAttribute<EVisibility>::CreateLambda([G, F] { return G.IsValid() && F(*G) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }); };
	const FLinearColor Cream(1.f, .94f, .8f), Yellow(1.f, .78f, .2f);

	SAssignNew(Hud, SOverlay).Visibility(EVisibility::HitTestInvisible)
	+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(24)
	[ Panel(Dynamic([](const AFarmGameMode& M) { return FString::Printf(TEXT("음악대 %d / 4   이웃 %d / 5   보물 %d / %d"), M.BandSize(), M.Story->Helped(), M.Found, M.Total); }), 20, Yellow) ]
	+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(24, 84, 24, 24)
	[
		SNew(SBorder).Padding(FMargin(18, 10)).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.02f, .05f, .02f, .5f))
		.Visibility(ShowIf([](const AFarmGameMode& M) { return M.Chaos && !M.LocksInput(); }))
		[ SNew(STextBlock).Text(Dynamic([](const AFarmGameMode& M) { return M.PrankText(); })).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).ColorAndOpacity(Cream).LineHeightPercentage(1.25f) ]
	]
	+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(24)
	[ Panel(Dynamic([](const AFarmGameMode& M) { return M.Chaos->Combo > 1 ? FString::Printf(TEXT("소동 %d   %d연속!"), M.Chaos->Score, M.Chaos->Combo) : FString::Printf(TEXT("소동 %d"), M.Chaos->Score); }), 20, FLinearColor(1.f, .5f, .2f), ShowIf([](const AFarmGameMode& M) { return M.Chaos && M.Chaos->Score > 0; })) ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(24)
	[ Panel(Dynamic([](const AFarmGameMode& M) { return M.ToastText; }), 20, Cream, ShowIf([](const AFarmGameMode& M) { return M.ToastLeft > 0; })) ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(24, 24, 24, 120)
	[ Panel(Dynamic([](const AFarmGameMode& M) { return M.Hint(); }), 18, Yellow, ShowIf([](const AFarmGameMode& M) { return !M.Hint().IsEmpty(); })) ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(24)
	[ Panel(Dynamic([](const AFarmGameMode& M)
		{
			const AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(&M, 0));
			if (!P) return FString();
			const FAnimalSpec& S = GetAnimalSpec(P->GetKind());
			return FString::Printf(TEXT("%s   |   %s\nWASD 이동   마우스 왼쪽 / Space 점프   W 두 번 / Shift / 마우스 오른쪽 달리기   E 상호작용   1~4 친구 바꾸기   Tab 장난 목록"), *S.Label, *S.Ability);
		}), 14, Cream, ShowIf([](const AFarmGameMode& M) { return !M.LocksInput(); })) ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(24, 24, 24, 40)
	[
		SNew(SBox).WidthOverride(820).MinDesiredHeight(150).Visibility(ShowIf([](const AFarmGameMode& M) { return M.Story && M.Story->IsTalking(); }))
		[
			SNew(SBorder).Padding(FMargin(28, 18)).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.05f, .03f, .015f, .88f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[ SNew(STextBlock).Text(Dynamic([](const AFarmGameMode& M) { return M.Story->IsTalking() ? M.Story->CurrentLine().Who : FString(); })).Font(FCoreStyle::GetDefaultFontStyle("Bold", 18)).ColorAndOpacity(Yellow) ]
				+ SVerticalBox::Slot().FillHeight(1).Padding(0, 10)
				[ SNew(STextBlock).Text(Dynamic([](const AFarmGameMode& M) { return M.Story->IsTalking() ? M.Story->CurrentLine().Text : FString(); })).Font(FCoreStyle::GetDefaultFontStyle("Regular", 18)).ColorAndOpacity(Cream).AutoWrapText(true) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("E  계속"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(Yellow) ]
			]
		]
	];
	StaticCastSharedPtr<SOverlay>(Hud)->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(SBorder).Padding(FMargin(60, 36)).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.02f, .03f, .06f, .8f))
		.Visibility(ShowIf([](const AFarmGameMode& M) { return M.Finale && M.Finale->IsTitle(); }))
		[ SNew(STextBlock).Text(Dynamic([](const AFarmGameMode& M) { return M.Finale->TitleText(); })).Font(FCoreStyle::GetDefaultFontStyle("Bold", 24)).ColorAndOpacity(Cream).Justification(ETextJustify::Center) ]
	];
	View->AddViewportWidgetContent(Hud.ToSharedRef());
}

void AFarmGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	ToastLeft -= DeltaTime;
	if (AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		LeadBand(P, DeltaTime);
		AFarmTreasure* T = Nearest(P->GetActorLocation(), [](const AFarmTreasure* X) { return X->bRevealed; });
		if (T)
		{
			const FVector D = P->GetActorLocation() - T->GetActorLocation();
			if (D.Size2D() < 130 && FMath::Abs(D.Z - 50) < 110) Collect(T);
		}
	}
	if (SelfTest == TEXT("band")) TickSelfTest(DeltaTime);
	else if (SelfTest == TEXT("story")) Story->TickTest(DeltaTime);
	else if (SelfTest == TEXT("walk")) TickWalkTest();
	else if (SelfTest == TEXT("ram")) TickRamTest();
	else if (SelfTest == TEXT("hop")) TickHopTest();
	else if (SelfTest == TEXT("farmer")) TickFarmerTest();
	else if (SelfTest == TEXT("finale")) TickFinaleTest();
	else if (SelfTest == TEXT("jump")) { if (Step > 0) TickSelfTest(DeltaTime); else if (GetWorld()->GetTimeSeconds() > 3) Step = 13; }
}

// ---------------------------------------------------------------- Self test: plays the real rules, then quits

void AFarmGameMode::Check(bool bOk, const FString& What)
{
	Failures += bOk ? 0 : 1;
	UE_LOG(LogFarm, Display, TEXT("SELFTEST %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What);
}

void AFarmGameMode::FinishTest()
{
	UE_LOG(LogFarm, Display, TEXT("SELFTEST DONE failures=%d"), Failures);
	FPlatformMisc::RequestExit(false);
}

// Walks the donkey along every trail of the map, so each landmark can really be reached on foot
void AFarmGameMode::TickWalkTest()
{
	struct FRoute { const TCHAR* Name; TArray<FVector2D> Points; };
	static const FRoute Routes[] = { // Metres, as in Tools/farm_land.py
		{ TEXT("start hill to the farmyard"), { { -110, 0 }, { -96, -7 }, { -80, -4 }, { -62, 7 }, { -44, 2 }, { -28, -3 }, { -12, 3 }, { 0, 4 } } },
		{ TEXT("bridge and lookout"), { { 0, 4 }, { 6, 18 }, { 9, 34 }, { 20, 42 }, { 38, 42 }, { 45, 45 }, { 45, 57 }, { 46, 62 }, { 60, 80 }, { 72, 100 }, { 80, 105 }, { 88, 108 }, { 94, 102 }, { 98, 94 }, { 103, 81 }, { 106, 73 } } },
		{ TEXT("stone gate"), { { 46, 62 }, { 28, 72 }, { 10, 78 }, { 0, 84 }, { -9, 104 }, { 4, 107 }, { 18, 107 }, { 34, 121 }, { 22, 123 }, { 12, 123 }, { 2, 139 }, { 10, 140 }, { 10, 147 } } },
		{ TEXT("windmill"), { { 4, -18 }, { 18, -29 }, { 36, -50 }, { 54, -58 }, { 76, -50 }, { 97, -64 }, { 103, -88 }, { 90, -106 }, { 70, -104 }, { 62, -90 } } },
		{ TEXT("forest clearing"), { { 4, -18 }, { 0, -40 }, { -8, -60 }, { -16, -78 }, { -8, -96 } } },
		{ TEXT("orchard"), { { -44, 2 }, { -54, 20 }, { -70, 32 }, { -84, 46 } } } };
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || GetWorld()->GetTimeSeconds() < 2) return;
	if (Step >= UE_ARRAY_COUNT(Routes)) { FinishTest(); return; }
	UGameplayStatics::SetGlobalTimeDilation(this, 3.f);
	const FRoute& R = Routes[Step];
	if (Mark.X == 0) { P->Become(EAnimal::Donkey, OnGround(GetWorld(), FVector(R.Points[0] * 100, 0)) + FVector(0, 0, 10)); Mark.X = 1; StepTime = 0; }
	const FVector2D Goal = R.Points[int32(Mark.X)] * 100, Way = Goal - FVector2D(P->GetActorLocation());
	P->bAlwaysRun = true;
	P->AddMovementInput(FVector(Way.GetSafeNormal(), 0));
	if (P->GetController()) P->GetController()->SetControlRotation(FRotator(-15, FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), 0));
	StepTime += GetWorld()->GetDeltaSeconds();
	const bool bThere = Way.Size() < 150, bStuck = StepTime > 15;
	if (bThere) { Mark.X += 1; StepTime = 0; }
	if (bStuck || Mark.X >= R.Points.Num())
	{
		const FVector At = P->GetFeet() / 100;
		Check(!bStuck, FString::Printf(TEXT("donkey walks: %s (%s at %.0f %.0f, %.0f m high)"), R.Name, bStuck ? TEXT("stuck") : TEXT("arrived"), At.X, At.Y, At.Z));
		++Step;
		Mark.X = 0;
	}
}

// Runs over the hills and presses Space every second: each press has to become a jump
void AFarmGameMode::TickHopTest()
{
	static const TArray<FVector2D> Routes[] = {
		{ { -110, 0 }, { -96, -7 }, { -80, -4 }, { -62, 7 }, { -44, 2 }, { -28, -3 } },
		{ { -28, -3 }, { -44, 2 }, { -62, 7 }, { -80, -4 }, { -96, -7 }, { -110, 0 } },
		{ { 62, -90 }, { 70, -104 }, { 90, -106 }, { 103, -88 }, { 97, -64 }, { 76, -50 }, { 54, -58 }, { 36, -50 }, { 18, -29 } } };
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || GetWorld()->GetTimeSeconds() < 3) return;
	auto Space = [](bool bDown) { const FKeyEvent E(EKeys::SpaceBar, FModifierKeysState(), 0, false, 0, 0); if (bDown) FSlateApplication::Get().ProcessKeyDownEvent(E); else FSlateApplication::Get().ProcessKeyUpEvent(E); };
	if (Step >= UE_ARRAY_COUNT(Routes))
	{
		Check(Mark.Z >= Mark.Y && Mark.Y > 10, FString::Printf(TEXT("running over hills: %.0f presses, %.0f jumps"), Mark.Y, Mark.Z));
		FinishTest();
		return;
	}
	const TArray<FVector2D>& R = Routes[Step];
	P->bAlwaysRun = true;
	if (Mark.X == 0) { P->Become(EAnimal::Donkey, OnGround(GetWorld(), FVector(R[0] * 100, 0)) + FVector(0, 0, 10)); Mark.X = 1; StepTime = -1; FSlateApplication::Get().SetAllUserFocusToGameViewport(); }
	const FVector2D Way = R[int32(Mark.X)] * 100 - FVector2D(P->GetActorLocation());
	P->AddMovementInput(FVector(Way.GetSafeNormal(), 0));
	const float Was = StepTime;
	StepTime += GetWorld()->GetDeltaSeconds();
	if (Was < 0 && StepTime >= 0) { Space(true); ++Mark.Y; Top = 0; }
	if (Was < .1f && StepTime >= .1f) Space(false);
	if (StepTime >= 0 && StepTime < .3f) Top = FMath::Max<float>(Top, P->GetVelocity().Z);
	if (Was < .3f && StepTime >= .3f) Mark.Z += Top > 350;
	if (StepTime > 1.9f) StepTime = -.001f;
	if (Way.Size() < 200 && ++Mark.X >= R.Num()) { Space(false); ++Step; Mark.X = 0; }
}

// The whole last chapter: smoke over the forest, the night, the robbers, the new home
void AFarmGameMode::TickFinaleTest()
{
	using EPhase = AFarmFinale::EPhase;
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || GetWorld()->GetTimeSeconds() < 3) return;
	const float Dt = GetWorld()->GetDeltaSeconds();
	StepTime += Dt;
	auto Next = [&] { ++Step; StepTime = 0; Mark = FVector::ZeroVector; };
	auto Shot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("SelfTest") / Name, true, false); };
	auto At = [&](float T) { return StepTime >= T && StepTime - Dt < T; };
	auto Look = [&](const FVector& To) { if (P->GetController()) P->GetController()->SetControlRotation(FRotator(-14, (To - P->GetActorLocation()).Rotation().Yaw, 0)); };
	const FVector Fire = Finale->GetFire();
	const bool bFirst = StepTime <= Dt * 1.5f;
	switch (Step)
	{
	case 0:
		if (bFirst)
		{
			for (AFarmBuddy* B : Buddies) B->Join();
			P->Become(EAnimal::Donkey, OnGround(GetWorld(), FVector(0, -4500, 0)));
			for (int32 i = 0; i < AFarmFinale::PranksNeeded - 1; ++i) Chaos->Did(static_cast<EPrank>(i), 50);
		}
		if (At(1)) { Check(Finale->GetPhase() == EPhase::Locked, TEXT("four pranks are not enough")); Chaos->Did(EPrank::Scare, 50); }
		if (At(1.5f)) { Check(Finale->GetPhase() == EPhase::Ready && Story->IsTalking(), TEXT("fifth prank: smoke over the forest")); while (Story->IsTalking()) P->UseAbility(); }
		Look(Fire);
		if (At(5)) { Shot(TEXT("n1_smoke.png")); Check(Finale->GoalText().Contains(TEXT("앞쪽")), Finale->GoalText()); }
		if (StepTime < 6) break;
		Next();
		break;
	case 1:
		if (bFirst) P->Become(EAnimal::Donkey, OnGround(GetWorld(), Fire + FVector(-420, 480, 0)));
		Look(Fire);
		if (At(3.5f)) { Shot(TEXT("n2_house.png")); Check(IsTowerComplete() && Hint().Contains(TEXT("밤")), Hint()); }
		if (StepTime < 4) break;
		P->UseAbility();
		Check(Finale->GetPhase() == EPhase::Dusk && LocksInput(), TEXT("night begins"));
		Next();
		break;
	case 2:
		if (!Story->IsTalking() && StepTime < 12) break;
		if (Mark.X == 0) Mark.X = StepTime;
		if (StepTime < Mark.X + 6.5f) break;
		if (Mark.Y == 0) { Mark.Y = 1; Shot(TEXT("n3_robbers.png")); break; }
		if (StepTime < Mark.X + 7) break;
		Check(Finale->GetNight() == 1 && Story->IsTalking(), TEXT("robbers sit around the fire at night"));
		while (Story->IsTalking()) P->UseAbility();
		Check(Finale->GetPhase() == EPhase::Sneak && !LocksInput(), TEXT("free to sneak up"));
		Next();
		break;
	case 3:
		Look(Fire);
		if (At(2)) Shot(TEXT("n4_sneak.png"));
		if (StepTime < 2.6f) break;
		Check(Hint().Contains(TEXT("소리")), Hint());
		P->UseAbility();
		Check(Finale->GetPhase() == EPhase::Hunt, TEXT("shouting scares them: ") + ToastText);
		P->bAlwaysRun = true;
		Next();
		break;
	case 4: // Ram whoever is nearest
	{
		AFarmRobber* Best = nullptr;
		int32 Beaten = 0;
		for (AFarmRobber* R : Finale->GetRobbers())
		{
			Beaten += R->IsBeaten();
			if (R->CanBeHit() && (!Best || P->GetDistanceTo(R) < P->GetDistanceTo(Best))) Best = R;
		}
		if (At(1)) Shot(TEXT("n5_panic.png"));
		if (Best && StepTime > 1.2f) { P->AddMovementInput((Best->GetActorLocation() - P->GetActorLocation()).GetSafeNormal2D()); Look(Best->GetActorLocation()); }
		if (Beaten > 0 && Mark.Y == 0) Mark.Y = StepTime;
		if (Mark.Y > 0 && At(Mark.Y + .2f)) Shot(TEXT("n6_ram.png"));
		if (Finale->GetPhase() == EPhase::Hunt && StepTime < 50) break;
		Check(Beaten == 3, FString::Printf(TEXT("%d of 3 robbers chased off in %.0f s, %d crashes"), Beaten, StepTime, Chaos->Crashes));
		Next();
		break;
	}
	case 5:
		if (Finale->GetPhase() == EPhase::Ending && Mark.X == 0) Mark.X = StepTime;
		if (Mark.X > 0 && At(Mark.X + 4)) Shot(TEXT("n7_home.png"));
		if (Mark.X > 0 && StepTime > Mark.X + 5) while (Story->IsTalking()) P->UseAbility();
		if (Finale->GetPhase() == EPhase::Title && Mark.Y == 0) Mark.Y = StepTime;
		if (Mark.Y > 0 && At(Mark.Y + 1)) Shot(TEXT("n8_title.png"));
		if (Finale->GetPhase() != EPhase::Done && StepTime < 30) break;
		Check(Finale->GetPhase() == EPhase::Done && !LocksInput() && Finale->GetNight() == 0, TEXT("morning comes and play goes on"));
		Next();
		break;
	case 6:
		P->AddMovementInput(FVector(-1, 0, 0));
		if (StepTime < 3) break;
		{
			int32 Seen = 0;
			for (const AFarmRobber* R : Finale->GetRobbers()) Seen += !R->IsGone();
			Check(Seen == 0 && P->GetVelocity().Size2D() > 200 && P->GetController()->GetViewTarget() == P, FString::Printf(TEXT("robbers are gone (%d left) and the donkey walks"), Seen));
		}
		Next();
		break;
	default: FinishTest(); break;
	}
}

// Being chased, caught and getting away; mended fences; the list of pranks
void AFarmGameMode::TickFarmerTest()
{
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || GetWorld()->GetTimeSeconds() < 3) return;
	const float Dt = GetWorld()->GetDeltaSeconds();
	StepTime += Dt;
	P->bAlwaysRun = true;
	AFarmNeighbor* F = Story->GetNeighbor(EQuest::Farmer);
	auto Next = [&] { ++Step; StepTime = 0; Mark = FVector::ZeroVector; };
	auto Shot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("SelfTest") / Name, true, false); };
	auto Look = [&](const FVector& At) { if (P->GetController()) P->GetController()->SetControlRotation(FRotator(-16, (At - P->GetActorLocation()).Rotation().Yaw, 0)); };
	auto Fences = [&](int32* Near = nullptr) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* Best = nullptr;
		float Far = MAX_flt;
		for (TActorIterator<AFarmScatter> It(GetWorld()); It; ++It)
		{
			UInstancedStaticMeshComponent* I = It->Instances;
			if (!I->GetStaticMesh() || I->GetStaticMesh()->GetName() != TEXT("SM_Fence")) continue;
			for (int32 i = 0; i < I->GetInstanceCount(); ++i)
			{
				FTransform At;
				I->GetInstanceTransform(i, At, true);
				if (const float D = FVector::Dist2D(At.GetLocation(), F->HomeFeet); D < Far) { Far = D; Best = I; if (Near) *Near = i; }
			}
		}
		return Best;
	};
	const bool bFirst = StepTime <= Dt * 1.5f;
	switch (Step)
	{
	case 0:
		if (bFirst) { for (AFarmBuddy* B : Buddies) B->Join(); P->Become(EAnimal::Donkey, OnGround(GetWorld(), F->HomeFeet + FVector(-900, -700, 0))); }
		Look(F->GetActorLocation());
		if (StepTime < 4) break;
		Chaos->Score = 500;
		F->Knock(FVector(200, 100, 420));
		Next();
		break;
	case 1: // Stands still and gets caught
		Look(F->GetActorLocation());
		if (F->IsChasing() && Mark.X == 0) { Mark.X = StepTime; Check(true, TEXT("farmer gets up and gives chase: ") + ToastText); }
		if (Mark.X > 0 && StepTime > Mark.X + 1.1f && StepTime - Dt <= Mark.X + 1.1f)
		{
			Shot(TEXT("f1_chase.png"));
			Check(Chaos->Heat > .8f && Music->Synth->Tempo > 1.12f && Music->Synth->Target[5] == 1.f, FString::Printf(TEXT("music races during the chase, tempo %.2f"), Music->Synth->Tempo.load()));
		}
		if (Mark.X > 0 && !F->IsChasing() && Mark.Y == 0) { Mark.Y = StepTime; Check(Chaos->Score == 400 && !IsTowerComplete(), TEXT("caught: ") + ToastText); }
		if (Mark.Y > 0 && StepTime > Mark.Y + .35f && StepTime - Dt <= Mark.Y + .35f) Shot(TEXT("f2_caught.png"));
		if (StepTime < 16 && (Mark.Y == 0 || StepTime < Mark.Y + 5)) break;
		if (Mark.Y == 0) Check(false, TEXT("farmer never caught the donkey"));
		Next();
		break;
	case 2: // Runs away along the road
	{
		static const FVector2D Road[] = { { 0, 400 }, { -1200, 300 }, { -2800, -300 }, { -4400, 200 }, { -6200, 700 }, { -8000, -400 } };
		if (bFirst) { P->Become(EAnimal::Donkey, OnGround(GetWorld(), FVector(Road[0], 0))); F->PlaceAt(OnGround(GetWorld(), FVector(500, 700, 0)), 200); F->Chase(TEXT("거기 서!")); Mark.X = 1; }
		const FVector2D Way = Road[int32(Mark.X)] - FVector2D(P->GetActorLocation());
		P->AddMovementInput(FVector(Way.GetSafeNormal(), 0));
		if (Way.Size() < 200 && Mark.X < 5) Mark.X += 1;
		if (F->IsChasing() && StepTime < 26) break;
		Check(Chaos->Pranks[static_cast<int32>(EPrank::Escape)].IsDone(), FString::Printf(TEXT("got away after %.1f s: "), StepTime) + ToastText);
		Next();
		break;
	}
	case 3: // A broken fence is mended
		if (bFirst)
		{
			int32 i = 0;
			UInstancedStaticMeshComponent* Fence = Fences(&i);
			Top = Fence->GetInstanceCount();
			P->Become(EAnimal::Donkey, OnGround(GetWorld(), FVector(-3500, 0, 0)));
			Chaos->BreakFence(Fence, i, FVector(1, 0, 0), 800);
			Chaos->Gaps.Last().Since = -100;
			Pace = Fence->GetInstanceCount();
			F->PlaceAt(F->HomeFeet, F->HomeYaw);
		}
		if (Fences()->GetInstanceCount() < Top && StepTime < 25) break;
		Check(Pace == Top - 1 && Fences()->GetInstanceCount() == Top, FString::Printf(TEXT("farmer mends the fence, %.0f to %.0f and back after %.1f s"), Top, Pace, StepTime));
		F->PlaceAt(OnGround(GetWorld(), FVector(-900, -300, 0)), 0); // Far from home for the next step
		Next();
		break;
	case 4: // Finds the way home, around the buildings
		if (FVector::Dist2D(F->GetActorLocation(), F->HomeFeet) > 30 && StepTime < 25) break;
		Check(FVector::Dist2D(F->GetActorLocation(), F->HomeFeet) < 31, FString::Printf(TEXT("farmer walks home in %.1f s"), StepTime));
		Check(Music->Synth->Tempo == 1.f && Music->Synth->Target[5] == 0.f, FString::Printf(TEXT("music is calm again, heat %.2f"), Chaos->Heat));
		Next();
		break;
	case 5: // Every prank is possible on this map
	{
		int32 Hay = 0, Pumpkins = 0, Trees = 0;
		AFarmProp* Bale = nullptr;
		for (TActorIterator<AFarmProp> It(GetWorld()); It; ++It) { Pumpkins += It->bBursts; if (It->Name.Contains(TEXT("Hay"))) { ++Hay; Bale = *It; } }
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It) if (It->GetWorld() == GetWorld() && It->GetStaticMesh() && It->GetStaticMesh()->GetName().StartsWith(TEXT("SM_Farm_Tree"))) ++Trees;
		if (bFirst)
		{
			Check(Hay >= 2 && Pumpkins >= 10 && Trees > 0, FString::Printf(TEXT("%d bales, %d pumpkins, %d apple trees"), Hay, Pumpkins, Trees));
			Bale->HitAt = GetWorld()->GetTimeSeconds();
			Bale->Body->SetWorldLocation(FVector(-2600, 5000, 200), false, nullptr, ETeleportType::TeleportPhysics);
			Bale->Body->WakeRigidBody();
		}
		if (StepTime < 2) break;
		Check(Chaos->Pranks[static_cast<int32>(EPrank::Pond)].IsDone(), TEXT("bale in the pond counts: ") + ToastText);
		Next();
		break;
	}
	case 6: // Fill the list
		if (bFirst)
		{
			bFullList = true;
			Look(P->GetActorLocation() + FVector(100, 0, 0));
			for (int32 i = 0; i < Chaos->Pranks.Num(); ++i) if (i != static_cast<int32>(EPrank::Miller)) Chaos->Did(static_cast<EPrank>(i), 50);
			Check(Chaos->CountDone() == 9 && !ToastText.Contains(TEXT("전설")), TEXT("nine pranks done"));
		}
		if (StepTime > 1 && StepTime - Dt <= 1) { Chaos->Did(EPrank::Miller); Check(Chaos->CountDone() == 10 && ToastText.Contains(TEXT("전설")), ToastText); }
		if (StepTime > 1.4f && StepTime - Dt <= 1.4f) Shot(TEXT("f3_list.png"));
		if (StepTime < 5) break;
		Check(Effects->CountFlying() == 0, FString::Printf(TEXT("effects clear away, %d left"), Effects->CountFlying()));
		Next();
		break;
	default: FinishTest(); break;
	}
}

// Rams everything there is to ram, with the whole tower up
void AFarmGameMode::TickRamTest()
{
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || GetWorld()->GetTimeSeconds() < 3) return;
	const float Dt = GetWorld()->GetDeltaSeconds();
	StepTime += Dt;
	P->bAlwaysRun = true;
	auto Next = [&] { ++Step; StepTime = 0; Mark = FVector::ZeroVector; };
	auto Shot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("SelfTest") / Name, true, false); };
	auto Run = [&](const FVector2D& Dir) { P->AddMovementInput(FVector(Dir, 0)); P->GetController()->SetControlRotation(FRotator(-14, FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)) + 25, 0)); };
	// Finds a side with a clear run-up of 9 m and puts the donkey there
	auto Aim = [&](const AActor* At, const FVector& Spot)
	{
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(P);
		Query.AddIgnoredActor(At);
		for (int32 i = 0; i < 16; ++i)
		{
			const FVector Dir = FRotator(0, i * 22.5f, 0).Vector();
			const FVector From = OnGround(GetWorld(), Spot - Dir * 900) + FVector(0, 0, 110), To = OnGround(GetWorld(), Spot - Dir * 180) + FVector(0, 0, 110);
			if (FMath::Abs(From.Z - To.Z) > 80 || GetWorld()->SweepTestByChannel(From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(50, 60), Query)) continue;
			P->Become(EAnimal::Donkey, From - FVector(0, 0, 105));
			P->SetActorRotation(Dir.Rotation());
			Mark = Dir;
			return true;
		}
		return false;
	};
	auto FindProp = [&](const TCHAR* Name) -> AFarmProp* { for (TActorIterator<AFarmProp> It(GetWorld()); It; ++It) if (It->Name == Name && Aim(*It, It->GetActorLocation())) return *It; return nullptr; };
	auto Fences = [&] { int32 N = 0; for (TActorIterator<AFarmScatter> It(GetWorld()); It; ++It) if (It->Instances->GetStaticMesh() && It->Instances->GetStaticMesh()->GetName() == TEXT("SM_Fence")) N += It->Instances->GetInstanceCount(); return N; };
	const bool bFirst = StepTime <= Dt * 1.5f;
	if (Step < 6) Story->GetNeighbor(EQuest::Farmer)->CalmDown(); // Being chased has a run of its own: "farmer"

	switch (Step)
	{
	case 0:
		if (bFirst) { for (AFarmBuddy* B : Buddies) B->Join(); P->Become(EAnimal::Donkey, OnGround(GetWorld(), FVector(-3500, 0, 0))); }
		if (StepTime < 4) break;
		Check(IsTowerComplete(), TEXT("friends climb on by themselves"));
		Shot(TEXT("r1_tower.png"));
		Next();
		break;
	case 1: // Run, turn hard, jump
		if (bFirst) Pace = Top = 0;
		Run(FMath::Fmod(StepTime, 1.6f) < .8f ? FVector2D(1, 0) : FVector2D(.2f, 1));
		if (FMath::Fmod(StepTime, 1.6f) < Dt) P->JumpOrFlap();
		Pace = FMath::Max(Pace, float(Lean.Size()));
		for (AFarmBuddy* B : Buddies) Top = FMath::Max(Top, float(FVector::Dist2D(B->GetActorLocation(), P->GetActorLocation())));
		if (StepTime < 3) break;
		Check(IsTowerComplete() && Top < 95 && Pace > 6, FString::Printf(TEXT("tower holds while running and jumping, sways %.0f cm, top rider at most %.0f cm off"), Pace, Top));
		Next();
		break;
	case 2: case 3: case 4: // Hay, barrel, pumpkin
	{
		const TCHAR* Names[] = { TEXT("SM_Hay_01"), TEXT("SM_Barrel_01"), TEXT("SM_Pumpkin_01") };
		if (bFirst)
		{
			Target = FindProp(Names[Step - 2]);
			Top = Chaos->Score;
			if (!Target.IsValid()) { Check(false, FString(TEXT("no clear way to ")) + Names[Step - 2]); Next(); break; }
			Pace = Target->GetActorLocation().X;
		}
		if (StepTime > .8f && StepTime < 2.6f) Run(FVector2D(Mark));
		if (Step == 2 && Mark.Z == 0 && Chaos->Score > Top) { Mark.Z = StepTime; }
		if (Step == 2 && Mark.Z > 0 && StepTime > Mark.Z + .12f && StepTime - Dt <= Mark.Z + .12f) Shot(TEXT("r2_hay.png"));
		if (StepTime < 3.2f) break;
		if (Step == 4) Check(!Target.IsValid() && Chaos->Score > Top, FString::Printf(TEXT("pumpkin bursts, score %.0f to %d, donkey %.0f cm away, last words: %s"), Top, Chaos->Score, Target.IsValid() ? FVector::Dist2D(Target->GetActorLocation(), P->GetActorLocation()) : 0., *ToastText));
		else Check(Target.IsValid() && Target->GetVelocity().Size() < 3000 && Chaos->Score > Top && Target->GetActorLocation().Z > 100, FString::Printf(TEXT("%s flies off, score %d"), Names[Step - 2], Chaos->Score));
		Next();
		break;
	}
	case 5: // Through the pasture fence
		if (bFirst) { P->Become(EAnimal::Donkey, OnGround(GetWorld(), FVector(-3300, -900, 0))); Top = Fences(); }
		if (StepTime > .8f && StepTime < 2.6f) Run(FVector2D(0, -1));
		if (StepTime > 2.05f && StepTime - Dt <= 2.05f) Shot(TEXT("r3_fence.png"));
		if (StepTime < 3) break;
		Check(Fences() < Top && P->GetActorLocation().Y < -2100, FString::Printf(TEXT("donkey bursts through the fence, %.0f to %d pieces, now at y %.0f"), Top, Fences(), P->GetActorLocation().Y));
		Next();
		break;
	case 6: case 7: // A hen and the farmer
		if (bFirst)
		{
			Target = nullptr;
			if (Step == 6) { for (TActorIterator<AFarmCritter> It(GetWorld()); It && !Target.IsValid(); ++It) if (It->GetKind() == EAnimal::Hen && Aim(*It, It->GetActorLocation())) Target = *It; }
			else for (TActorIterator<AFarmNeighbor> It(GetWorld()); It; ++It) if (It->Quest == EQuest::Farmer && Aim(*It, It->GetActorLocation())) Target = *It;
			Top = Chaos->Knocked;
			Pace = 0;
			if (!Target.IsValid()) { Check(false, TEXT("no clear way to somebody")); Next(); break; }
		}
		if (Pace == 0 && StepTime > .5f && StepTime < 4 && Target.IsValid())
		{
			Run(FVector2D(Target->GetActorLocation() - P->GetActorLocation()).GetSafeNormal());
			if (Step == 6 ? CastChecked<AFarmCritter>(Target.Get())->Tumble.IsActive() : CastChecked<AFarmNeighbor>(Target.Get())->Tumble.IsActive()) { Pace = StepTime; }
		}
		if (Step == 7 && Pace > 0 && StepTime > Pace + .3f && StepTime - Dt <= Pace + .3f) Shot(TEXT("r4_farmer.png"));
		if (StepTime < 7) break;
		Check(Pace > 0 && Chaos->Knocked > Top && FMath::Abs(Target->GetActorRotation().Roll) < 1 && FMath::Abs(Target->GetActorLocation().Z - OnGround(GetWorld(), Target->GetActorLocation()).Z) < 60, Step == 6 ? TEXT("hen is bowled over and gets up") : TEXT("farmer is bowled over and gets up: ") + ToastText);
		Next();
		break;
	case 8: // Crate with a treasure in it
		if (bFirst)
		{
			AFarmTreasure* T = Nearest(FVector(2500, -1900, 0), [](const AFarmTreasure* X) { return X->Hide == EHide::Crate; });
			Target = T;
			Top = Chaos->Broken;
			if (!Aim(T, T->GetActorLocation())) { Check(false, TEXT("no clear way to the crate")); Next(); break; }
		}
		if (StepTime > .8f && StepTime < 2) Run(FVector2D(Mark));
		if (StepTime < 2.5f) break;
		Check(Chaos->Broken > Top && (!Target.IsValid() || CastChecked<AFarmTreasure>(Target.Get())->bRevealed), TEXT("crate breaks open"));
		Next();
		break;
	case 9: // Into the barn wall
		if (bFirst) { P->Become(EAnimal::Donkey, OnGround(GetWorld(), FVector(600, -1450, 0))); P->SetActorRotation(FRotator::ZeroRotator); Top = Chaos->Crashes; Pace = 0; }
		if (StepTime > 2.5f && Pace == 0) { Run(FVector2D(1, 0)); if (StepTime - Dt <= 2.5f) Check(IsTowerComplete(), TEXT("tower is up before the crash")); }
		if (Pace == 0 && Chaos->Crashes > Top) { Pace = StepTime; Check(!IsTowerComplete(), FString::Printf(TEXT("tower comes down on a wall at x %.0f"), P->GetActorLocation().X)); }
		if (Pace > 0 && StepTime > Pace + .45f && StepTime - Dt <= Pace + .45f) Shot(TEXT("r5_crash.png"));
		if (StepTime < 5.f || (Pace > 0 && !IsTowerComplete() && StepTime < 12)) break;
		Check(Pace > 0 && IsTowerComplete(), FString::Printf(TEXT("everybody climbs back on, %.1f s after the crash"), StepTime - Pace));
		Next();
		break;
	case 10: // One friend jumps off and back on; the tower shouts
		if (bFirst) { P->Become(EAnimal::Donkey, OnGround(GetWorld(), FVector(-3500, 0, 0))); P->UseAbility(); Check(ToastText.Contains(TEXT("꼬끼오")), TEXT("they all shout: ") + ToastText); }
		if (Mark.X == 0 && StepTime > 3) { Mark.X = 1; Check(SwitchTo(P, EAnimal::Cat) && P->GetKind() == EAnimal::Cat, TEXT("cat jumps off")); }
		if (StepTime < 5) break;
		Check(SwitchTo(P, EAnimal::Donkey) && P->GetKind() == EAnimal::Donkey, TEXT("back to the donkey"));
		Next();
		break;
	case 11:
		if (StepTime < 4) break;
		Check(IsTowerComplete(), TEXT("tower forms again"));
		Next();
		break;
	default: FinishTest(); break;
	}
}

void AFarmGameMode::TickSelfTest(float DeltaTime)
{
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P) return;
	StepTime += DeltaTime;
	auto Next = [&] { ++Step; StepTime = 0; Mark = P->GetActorLocation(); };
	auto Shot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("SelfTest") / Name, true, false); };
	auto Land = [&](FVector At) { return OnGround(GetWorld(), At); };
	auto Put = [&](FVector At) { P->GetCharacterMovement()->StopMovementImmediately(); P->SetActorLocation(Land(At) + FVector(0, 0, 90)); };
	auto First = [&](EHide H) { return Nearest(P->GetActorLocation(), [H](const AFarmTreasure* T) { return T->Hide == H; }); };

	auto Any = [](const AFarmTreasure*) { return true; };
	auto Joined = [&](EAnimal K) { return Buddies.FindByPredicate([K](const AFarmBuddy* B) { return B->Kind == K; }); };
	auto Walk = [&](const FVector& To) { P->AddMovementInput((To - P->GetActorLocation()).GetSafeNormal2D()); };
	const bool bFirst = StepTime < DeltaTime * 1.5f;

	switch (Step)
	{
	case 0:
		if (StepTime < 3) break;
		Check(P->GetCharacterMovement()->IsMovingOnGround() && P->GetKind() == EAnimal::Donkey, TEXT("starts as the donkey, on the ground"));
		{
			int32 Real = 0, All = 0;
			for (TObjectIterator<UAnimalVisual> It; It; ++It) if (It->GetWorld() == GetWorld()) { ++All; Real += It->IsFullyAnimated(); }
			Check(Real == All && All == 26, FString::Printf(TEXT("animals using pack mesh with idle, walk and run: %d/%d"), Real, All));
		}
		Check(!SwitchTo(P, EAnimal::Cat) && P->GetKind() == EAnimal::Donkey, TEXT("cannot switch to someone not met yet"));
		Shot(TEXT("1_start.png"));
		Next();
		break;
	case 1: // Meet the three friends with E
	{
		const TObjectPtr<AFarmBuddy>* B = Buddies.FindByPredicate([](const AFarmBuddy* X) { return !X->bJoined; });
		if (!B) { Check(BandSize() == 4, TEXT("all four band members met")); Put(FVector(-3500, 0, 90)); Next(); break; }
		if (bFirst) Put((*B)->GetActorLocation() + FVector(-220, 0, 0));
		else if (StepTime > .7f)
		{
			if ((*B)->Kind == EAnimal::Cat) Shot(TEXT("2_meet.png"));
			const int32 Before = BandSize();
			P->UseAbility();
			while (Story->IsTalking()) P->UseAbility();
			Check(BandSize() == Before + 1, FString::Printf(TEXT("%s joins"), *GetAnimalSpec((*B)->Kind).Key));
			StepTime = 0;
		}
		break;
	}
	case 2: // They climb onto the donkey
		Walk(FVector(5000, 0, 0));
		if (StepTime < 9) break;
		for (AFarmBuddy* B : Buddies)
		{
			Check(B->IsRiding() && B->GetFeet().Z - P->GetFeet().Z > 90, FString::Printf(TEXT("%s rides along, %.0f cm up"), *GetAnimalSpec(B->Kind).Key, B->GetFeet().Z - P->GetFeet().Z));
		}
		if (P->GetController()) P->GetController()->SetControlRotation(FRotator(-20, 150, 0));
		Next();
		break;
	case 3:
		if (StepTime < .8f) break;
		Shot(TEXT("3_band.png"));
		{
			AFarmBuddy* B = *Joined(EAnimal::Dog);
			const FVector BuddyAt = B->GetActorLocation(), PlayerAt = P->GetActorLocation();
			Check(SwitchTo(P, EAnimal::Dog) && P->GetKind() == EAnimal::Dog && B->Kind == EAnimal::Donkey, TEXT("switching swaps the two animals"));
			Check(FVector::Dist2D(P->GetActorLocation(), BuddyAt) < 5 && FVector::Dist2D(B->GetActorLocation(), PlayerAt) < 5, TEXT("control moves to where the friend stood"));
		}
		Next();
		break;
	case 4: // Look at a friend and press E
	{
		P->GetController()->SetControlRotation(((*Joined(EAnimal::Donkey))->GetActorLocation() - P->GetActorLocation()).Rotation());
		if (StepTime < 1.5f) break;
		const AFarmBuddy* B = BuddyInView(P);
		const EAnimal Want = B ? B->Kind : P->GetKind();
		P->UseAbility();
		Check(B && P->GetKind() == Want, TEXT("looking at a friend and pressing E takes control"));
		P->Become(EAnimal::Dog, Land(FVector(0, -600, 0)));
		P->GetController()->SetControlRotation(FRotator(-18, -90, 0));
		for (AFarmBuddy* X : Buddies) X->Init(X->Kind, Land(FVector(0, 600, 0))); // Out of view
		Next();
		break;
	}
	case 5:
		if (StepTime < .3f) break;
		P->UseAbility();
		Check(ToastText.Contains(TEXT("킁킁")), TEXT("dog sniffs: ") + ToastText);
		Next();
		break;
	case 6: // Walk to every open treasure
		if (AFarmTreasure* T = First(EHide::Open))
		{
			if (bFirst) { Mark.X = Treasures.Num(); Put(T->GetActorLocation() + FVector(-200, 0, 60)); }
			else Walk(T->GetActorLocation());
			if (Treasures.Num() < Mark.X) StepTime = 0;
			if (StepTime > 5) { Check(false, TEXT("walk to ") + T->Label); T->Destroy(); Treasures.Remove(T); StepTime = 0; }
		}
		else { Check(Found == 3, FString::Printf(TEXT("open treasures collected by walking (%d/3)"), Found)); Next(); }
		break;
	case 7: // Each hiding place opens for exactly one animal
	{
		const TPair<EHide, EAnimal> Rules[] = { { EHide::Buried, EAnimal::Dog }, { EHide::Crate, EAnimal::Donkey }, { EHide::Tree, EAnimal::Cat } };
		for (const auto& Rule : Rules)
		{
			while (AFarmTreasure* T = Nearest(P->GetActorLocation(), [&Rule](const AFarmTreasure* X) { return X->Hide == Rule.Key && !X->bRevealed; }))
			{
				const FVector Feet = Land(T->GetActorLocation() + FVector(-200, 0, 0)) + FVector(0, 0, 25);
				bool bOnlyRight = true;
				for (EAnimal K : { EAnimal::Donkey, EAnimal::Dog, EAnimal::Cat, EAnimal::Rooster })
				{
					if (K == Rule.Value) continue;
					bOnlyRight &= P->Become(K, Feet);
					bOnlyRight &= AbilityTarget(P) != T;
				}
				bOnlyRight &= P->Become(Rule.Value, Feet);
				P->UseAbility();
				Check(bOnlyRight && T->bRevealed, T->Label + TEXT(" opens only for the right animal"));
				if (!T->bRevealed) { Treasures.Remove(T); T->Destroy(); }
			}
		}
		Next();
		break;
	}
	case 8: // Walk onto each revealed one
	{
		AFarmTreasure* T = Nearest(P->GetActorLocation(), [](const AFarmTreasure* X) { return X->Hide != EHide::High; });
		if (!T) { Check(Found == 12, FString::Printf(TEXT("uncovered treasures collected (%d/12)"), Found)); Next(); break; }
		if (FVector::Dist2D(P->GetActorLocation(), T->GetActorLocation()) > 420) Put(T->GetActorLocation() + FVector(-250, 0, 90));
		Walk(T->GetActorLocation());
		if (StepTime > 18) { Check(false, TEXT("reach ") + T->Label); Treasures.Remove(T); T->Destroy(); StepTime = 0; }
		break;
	}
	case 9: case 10: // Neither strong jumper gets up to high treasure
		if (AFarmTreasure* T = Nearest(FVector(0, 2800, 0), Any))
		{
			if (bFirst) { Mark.X = Found; P->Become(Step == 9 ? EAnimal::Donkey : EAnimal::Cat, Land(T->GetActorLocation() + FVector(-480, 0, 0))); }
			else if (StepTime > .4f) { Walk(T->GetActorLocation()); P->JumpOrFlap(); }
			if (StepTime > 3) { Check(Found == int32(Mark.X), GetAnimalSpec(P->GetKind()).Key + TEXT(" cannot reach high treasure")); Next(); }
		}
		break;
	case 11: // Fly to every high treasure with real flaps
		if (AFarmTreasure* T = Nearest(P->GetActorLocation(), Any))
		{
			const FVector Goal = T->GetActorLocation();
			if (bFirst) { Mark.X = Treasures.Num(); P->Become(EAnimal::Rooster, Land(Goal + FVector(-560, 0, 0))); }
			else if (StepTime > .6f)
			{
				if (P->GetVelocity().Z < 40 && P->GetActorLocation().Z < Goal.Z + 90) P->JumpOrFlap();
				if (P->GetActorLocation().Z > Goal.Z + 25) Walk(Goal);
			}
			if (Treasures.Num() < Mark.X) StepTime = 0;
			if (StepTime > 14) { Check(false, FString::Printf(TEXT("fly to %s at %s, got to %s"), *T->Label, *Goal.ToCompactString(), *P->GetActorLocation().ToCompactString())); Treasures.Remove(T); T->Destroy(); StepTime = 0; }
		}
		else { Check(Found == Total && Total == 15, FString::Printf(TEXT("all treasure found (%d/%d)"), Found, Total)); Next(); }
		break;
	case 12: if (StepTime > .5f) { Shot(TEXT("4_all.png")); Next(); Step = 24; } break; // The jumps are a run of their own: "jump"
	case 13: case 14: case 15: case 16: case 17: case 18: case 19: case 20: case 21: // Every animal jumps, walking and running, with real key events
	{
		// Step 21: letting go of Shift goes back to walking
		const bool bTap = Step == 21, bRun = Step % 2 == 0 || bTap;
		const EAnimal Kind = bTap ? EAnimal::Donkey : static_cast<EAnimal>((Step - 13) / 2);
		auto Key = [&](FKey K, bool bDown)
		{
			const FKeyEvent Event(K, FModifierKeysState(bRun, false, false, false, false, false, false, false, false), 0, false, 0, 0);
			if (bDown) FSlateApplication::Get().ProcessKeyDownEvent(Event); else FSlateApplication::Get().ProcessKeyUpEvent(Event);
		};
		if (bFirst) { Put(FVector(-3500, 0, 90)); Top = -1; }
		if (Top < 0)
		{
			if (StepTime < .4f) break; // Or W would count as pressed twice
			P->Become(Kind); // Earlier steps changed animals this way too, so there may be no friend to swap with
			StepTime = DeltaTime;
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
			P->GetController()->SetControlRotation(FRotator(-15, 0, 0));
			Put(FVector(-3500, 0, 90));
			Top = 0;
			if (bRun) Key(EKeys::LeftShift, true);
			Key(EKeys::W, true);
		}
		else if (bTap && StepTime > .1f && StepTime - DeltaTime <= .1f) Key(EKeys::LeftShift, false);
		else if (StepTime > 1.2f && Top == 0) { Pace = P->GetVelocity().Size2D(); Key(EKeys::SpaceBar, true); Top = 1; }
		else if (Top > 0) Top = FMath::Max<float>(Top, P->GetFeet().Z - Land(P->GetActorLocation()).Z);
		if (StepTime < 1.9f) break;
		Key(EKeys::SpaceBar, false); Key(EKeys::W, false);
		if (bRun && !bTap) Key(EKeys::LeftShift, false);
		Check(P->GetKind() == Kind && Top > 60 && (Pace > GetAnimalSpec(Kind).Walk + 50) == (bRun && !bTap), FString::Printf(TEXT("%s jumps while %s: %.0f cm high at %.0f cm/s"), *GetAnimalSpec(Kind).Key, bTap ? TEXT("walking again after letting go of Shift") : bRun ? TEXT("running") : TEXT("walking"), Top, Pace));
		Next();
		break;
	}
	case 22: // W twice and hold runs and jumps without Shift; letting go ends it
	{
		auto Key = [](FKey K, bool bDown) { const FKeyEvent E(K, FModifierKeysState(), 0, false, 0, 0); if (bDown) FSlateApplication::Get().ProcessKeyDownEvent(E); else FSlateApplication::Get().ProcessKeyUpEvent(E); };
		auto At = [&](float T) { return StepTime >= T && StepTime - DeltaTime < T; };
		if (bFirst) { Put(FVector(-3500, 0, 90)); Top = Pace = 0; }
		if (At(.5f) || At(.68f) || At(3.5f)) Key(EKeys::W, true);
		if (At(.58f) || At(2.9f)) Key(EKeys::W, false);
		if (At(1.7f)) { Pace = P->GetVelocity().Size2D(); Key(EKeys::SpaceBar, true); }
		if (At(1.8f)) Key(EKeys::SpaceBar, false);
		if (StepTime > 1.7f && StepTime < 2.8f) Top = FMath::Max<float>(Top, P->GetFeet().Z - Land(P->GetActorLocation()).Z);
		if (StepTime < 4.5f) break;
		Key(EKeys::W, false);
		Check(Pace > 850 && Top > 60 && P->GetVelocity().Size2D() < 400, FString::Printf(TEXT("W twice runs at %.0f cm/s and jumps %.0f cm, a single W afterwards walks at %.0f cm/s"), Pace, Top, P->GetVelocity().Size2D()));
		Next();
		break;
	}
	case 23: // The left mouse button jumps while running diagonally
	{
		auto Key = [](FKey K, bool bDown) { const FKeyEvent E(K, FModifierKeysState(), 0, false, 0, 0); if (bDown) FSlateApplication::Get().ProcessKeyDownEvent(E); else FSlateApplication::Get().ProcessKeyUpEvent(E); };
		auto At = [&](float T) { return StepTime >= T && StepTime - DeltaTime < T; };
		APlayerController* PC = Cast<APlayerController>(P->GetController());
		if (bFirst) { Put(FVector(-3500, 0, 90)); Top = 0; }
		if (At(.5f)) for (FKey K : { EKeys::W, EKeys::D, EKeys::LeftShift }) Key(K, true);
		if (At(1.5f)) { Pace = P->GetVelocity().Size2D(); PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Pressed, 1.f)); }
		if (At(1.6f)) PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Released, 0.f));
		if (StepTime > 1.5f) Top = FMath::Max<float>(Top, P->GetFeet().Z - Land(P->GetActorLocation()).Z);
		if (StepTime < 2.6f) break;
		for (FKey K : { EKeys::W, EKeys::D, EKeys::LeftShift }) Key(K, false);
		Check(Pace > 850 && Top > 60, FString::Printf(TEXT("left click jumps %.0f cm while running diagonally at %.0f cm/s"), Top, Pace));
		Next();
		break;
	}
	case 24: if (StepTime > 1.f) { FinishTest(); Next(); } break;
	default: break;
	}
}
