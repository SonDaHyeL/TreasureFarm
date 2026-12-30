#include "FarmAnimals.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "Sound/SoundAttenuation.h"
#include "UObject/StrongObjectPtr.h"
#include "FarmGame.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

/** Space as the keyboard reports it: one frame earlier than the game, and also when an IME takes Shift+Space. */
static bool IsSpaceHeldOnKeyboard()
{
#if PLATFORM_WINDOWS
	return FApp::HasFocus() && (::GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
#else
	return false;
#endif
}

const FAnimalSpec& GetAnimalSpec(EAnimal Kind)
{
	static const FAnimalSpec Specs[] = {
		{ TEXT("Donkey_01"), TEXT("당나귀"), TEXT("Shift로 달려가 들이받기   E: 다 같이 소리치기"), 45, 73, 380, 900, 560, FLinearColor(.3f,.27f,.25f), FLinearColor(.75f,.7f,.62f) },
		{ TEXT("Dog_03"), TEXT("개"), TEXT("E: 흙더미 파기, 킁킁 보물 냄새 맡기"), 30, 42, 330, 700, 480, FLinearColor(.55f,.27f,.09f), FLinearColor(.95f,.85f,.7f) },
		{ TEXT("Cat_04"), TEXT("고양이"), TEXT("E: 나무를 타고 올라 걸린 보물 떨어뜨리기"), 18, 20, 300, 680, 620, FLinearColor(.95f,.42f,.08f), FLinearColor(.98f,.88f,.75f) },
		{ TEXT("Chicken_03"), TEXT("수탉"), TEXT("공중에서 Space 연타: 날갯짓   E: 꼬끼오! 동물 부르기"), 20, 26, 260, 500, 450, FLinearColor(.6f,.16f,.03f), FLinearColor(.9f,.05f,.03f) },
		{ TEXT("Cow_01"), TEXT("젖소"), TEXT(""), 50, 85, 90, 300, 300, FLinearColor(.92f,.92f,.9f), FLinearColor(.05f,.05f,.05f) },
		{ TEXT("Sheep_01"), TEXT("양"), TEXT(""), 38, 48, 90, 300, 300, FLinearColor(.93f,.9f,.82f), FLinearColor(.1f,.08f,.07f) },
		{ TEXT("Duck_01"), TEXT("오리"), TEXT(""), 20, 29, 70, 200, 300, FLinearColor(.95f,.8f,.15f), FLinearColor(.95f,.35f,.02f) },
		{ TEXT("Chicken_01"), TEXT("암탉"), TEXT(""), 20, 26, 70, 200, 300, FLinearColor(.95f,.93f,.88f), FLinearColor(.9f,.1f,.05f) },
	};
	return Specs[static_cast<int32>(Kind)];
}

UStaticMeshComponent* AddShape(AActor* Owner, USceneComponent* Parent, const TCHAR* Shape, FVector Location, FVector Size,
	FLinearColor Color, FRotator Rotation, bool bCollide)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape)));
	C->SetupAttachment(Parent);
	C->SetRelativeLocationAndRotation(Location, Rotation);
	C->SetRelativeScale3D(Size / 100.f);
	C->SetCollisionProfileName(bCollide ? TEXT("BlockAll") : TEXT("NoCollision"));
	C->RegisterComponent();
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, C);
		M->SetVectorParameterValue(TEXT("Color"), Color);
		C->SetMaterial(0, M);
	}
	return C;
}

FVector OnGround(const UWorld* World, FVector At, bool bFloats)
{
	static TWeakObjectPtr<const UWorld> Known;
	static TArray<TWeakObjectPtr<UPrimitiveComponent>> Land;
	if (Known != World)
	{
		Known = World;
		Land.Reset();
		for (TActorIterator<AActor> It(World); It; ++It) if (It->ActorHasTag(TEXT("Ground"))) Land.Add(Cast<UPrimitiveComponent>(It->GetRootComponent()));
	}
	At.Z = 0;
	const FVector2D Spot(At.X + .37, At.Y + .37); // The land is made of tiles, and a trace exactly on a seam can miss both
	for (const TWeakObjectPtr<UPrimitiveComponent>& L : Land)
	{
		FHitResult Hit;
		if (L.IsValid() && L->Bounds.GetBox().IsInsideXY(FVector(Spot, 0)) && L->LineTraceComponent(Hit, FVector(Spot, 30000), FVector(Spot, -5000), FCollisionQueryParams(NAME_None, true)))
		{
			At.Z = Hit.ImpactPoint.Z;
			break;
		}
	}
	// The pond, as laid out in Tools/farm_land.py
	if (bFloats && FVector2D((At.X + 2000) / 2200, (At.Y - 5600) / 1700).Size() < 1) At.Z = FMath::Max(At.Z, 78.);
	return At;
}

void Call(UWorld* World, EAnimal Kind, const FVector& At, float Volume, float Pitch)
{
	static const TCHAR* Names[] = { TEXT("Horse/Animal_Horse_0"), TEXT("Dog/Animal_Dog_"), TEXT("Cat/Animal_Cat_Miaw_0"), TEXT("Chicken/Animal_Chicken_Roster_0"),
		TEXT("Cow/Animal_Cow_Moo_0"), TEXT("Sheep/Animal_Sheep_0"), TEXT("Duck/Animal_Duck_0"), TEXT("Chicken/Animal_Chicken_0") };
	const FString Stem = Names[static_cast<int32>(Kind)];
	const FString Name = (Kind == EAnimal::Dog ? Stem + (FMath::RandBool() ? TEXT("Close") : TEXT("Shepherd")) : Stem + FString::FromInt(Kind == EAnimal::Cow ? 3 + FMath::RandRange(0, 2) : Kind == EAnimal::Hen ? (FMath::RandBool() ? 3 : 6) : FMath::RandRange(1, 3))) + TEXT("_Wav"); // The other hen recordings are long, more a background than a call
	const FString Package = TEXT("/Game/Anima_Sfx_Pack/WAV/") + Name;
	USoundBase* Sound = FPackageName::DoesPackageExist(Package) ? LoadObject<USoundBase>(nullptr, *(Package + TEXT(".") + FPaths::GetBaseFilename(Package))) : nullptr;
	if (!Sound) { UE_LOG(LogTemp, Warning, TEXT("No animal sound %s"), *Package); return; }
	static TStrongObjectPtr<USoundAttenuation> Fade;
	if (!Fade.IsValid())
	{
		Fade.Reset(NewObject<USoundAttenuation>());
		Fade->Attenuation.AttenuationShapeExtents = FVector(500);
		Fade->Attenuation.FalloffDistance = 3000;
	}
	UGameplayStatics::PlaySoundAtLocation(World, Sound, At, FRotator::ZeroRotator, Volume, Pitch * FMath::FRandRange(.95f, 1.05f), 0, Fade.Get());
}

UStaticMeshComponent* AddProp(AActor* Owner, USceneComponent* Parent, const FString& Name, FVector Location, FRotator Rotation, FVector Scale)
{
	const FString Package = TEXT("/Game/Animals/Meshes/SM_") + Name;
	if (!FPackageName::DoesPackageExist(Package)) return nullptr;
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".SM_") + Name));
	if (!Mesh) return nullptr;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(Parent);
	C->SetRelativeTransform(FTransform(Rotation, Location, Scale));
	C->SetCollisionProfileName(TEXT("NoCollision"));
	C->RegisterComponent();
	return C;
}

bool StepAround(AActor* Who, FVector& Feet, float& Side, const FVector& Goal, float Speed, float DeltaTime, bool& bFence)
{
	const FVector Way = (Goal - Feet).GetSafeNormal2D();
	FCollisionQueryParams Query;
	Query.AddIgnoredActor(Who);
	for (float Angle : { 0.f, 30.f, 60.f, 95.f, -30.f, -60.f, -95.f, 135.f, -135.f })
	{
		const FVector Dir = Way.RotateAngleAxis(Angle * Side, FVector::UpVector);
		const FVector Ahead = OnGround(Who->GetWorld(), Feet + Dir * 90);
		if (Ahead.Z > Feet.Z + 95) continue; // Too steep
		bFence = false;
		FHitResult Hit;
		if (Who->GetWorld()->SweepSingleByObjectType(Hit, Feet + FVector(0, 0, 85), Ahead + FVector(0, 0, 85), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(32), Query))
		{
			const UStaticMeshComponent* M = Cast<UStaticMeshComponent>(Hit.GetComponent());
			bFence = M && M->GetStaticMesh() && M->GetStaticMesh()->GetName() == TEXT("SM_Fence");
			if (!bFence && Hit.ImpactNormal.Z < .6f) continue;
		}
		if (Angle != 0 && Angle * Side * Side < 0) Side = -Side; // Keep going round the same way
		Feet = OnGround(Who->GetWorld(), Feet + Dir * FMath::Min<double>(Speed * DeltaTime, FVector::Dist2D(Goal, Feet)));
		Who->SetActorLocationAndRotation(Feet, FMath::RInterpTo(Who->GetActorRotation(), FRotator(0, Dir.Rotation().Yaw, 0), DeltaTime, 9));
		return true;
	}
	return false;
}

// ---------------------------------------------------------------- Visual

void UAnimalVisual::Setup(EAnimal Kind)
{
	for (USceneComponent* P : Parts) { if (P) P->DestroyComponent(); }
	Parts.Reset();
	Legs.Reset();
	if (Skeletal) { Skeletal->DestroyComponent(); Skeletal = nullptr; }
	Idle = Walk = Run = Playing = nullptr;

	const FAnimalSpec& Spec = GetAnimalSpec(Kind);
	Floor = -Spec.HalfHeight;
	SetRelativeLocation(FVector(0, 0, Floor));
	if (!TrySetupPackMesh(Spec)) BuildStandIn(Kind, Spec);
}

bool UAnimalVisual::TrySetupPackMesh(const FAnimalSpec& Spec)
{
	// Pack naming: SKM_Dog_01 is a mesh, ANIM_Dog_01_Anim_Dog_Walk works for every dog.
	const FString Dir = TEXT("/Game/Animals/");
	auto Path = [](const FString& Folder, const FString& Name) { return Folder + TEXT("/Domestic_Animals/") + Name + TEXT(".") + Name; };
	const FString MeshPath = Path(Dir + TEXT("Skeletal_Meshes"), TEXT("SKM_") + Spec.Key);
	if (!FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(MeshPath))) return false;
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *MeshPath);
	if (!Mesh) return false;
	const FString Species = Spec.Key.LeftChop(3);
	auto Anim = [&](const TCHAR* Action)
	{
		return LoadObject<UAnimSequence>(nullptr, *Path(Dir + TEXT("Animations"), FString::Printf(TEXT("ANIM_%s_01_Anim_%s_%s"), *Species, *Species, Action)));
	};
	Idle = Anim(TEXT("Idle"));
	Walk = Anim(TEXT("Walk"));
	Run = Anim(TEXT("Run"));

	Skeletal = NewObject<USkeletalMeshComponent>(GetOwner());
	Skeletal->SetupAttachment(this);
	Skeletal->SetSkeletalMesh(Mesh);
	Skeletal->SetRelativeRotation(FRotator(0, -90, 0));
	Skeletal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Skeletal->RegisterComponent();
	return true;
}

void UAnimalVisual::BuildStandIn(EAnimal Kind, const FAnimalSpec& S)
{
	AActor* O = GetOwner();
	const float H = S.HalfHeight * 2.f;
	auto Add = [&](const TCHAR* Shape, FVector L, FVector Size, FLinearColor Color, FRotator R = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* C = AddShape(O, this, Shape, L * H, Size * H, Color, R);
		Parts.Add(C);
		return C;
	};
	const FLinearColor Black(.01f, .01f, .01f);
	const bool bComb = Kind == EAnimal::Rooster || Kind == EAnimal::Hen;
	const bool bBird = bComb || Kind == EAnimal::Duck;

	if (bBird)
	{
		Add(TEXT("Sphere"), { 0, 0, .48f }, { .85f, .6f, .58f }, S.Body);
		Add(TEXT("Sphere"), { .33f, 0, .88f }, { .36f, .32f, .38f }, S.Body);
		Add(TEXT("Cone"), { .55f, 0, .86f }, { .14f, .14f, .2f }, FLinearColor(1.f, .4f, .02f), FRotator(-90, 0, 0));
		Add(TEXT("Cone"), { -.42f, 0, .66f }, { .3f, .3f, .4f }, S.Body, FRotator(40, 0, 0));
		if (Kind == EAnimal::Rooster) for (float P : { 20.f, 45.f, 70.f }) Add(TEXT("Cone"), { -.55f, 0, .85f }, { .14f, .1f, .6f }, FLinearColor(.02f, .16f, .12f), FRotator(P, 0, 0));
		if (bComb) Add(TEXT("Sphere"), { .33f, 0, 1.08f }, { .24f, .07f, .16f }, S.Accent);
		for (float Y : { -.3f, .3f }) Add(TEXT("Sphere"), { -.03f, Y, .52f }, { .5f, .12f, .34f }, S.Body * .85f);
		for (float Y : { -.15f, .15f }) Add(TEXT("Sphere"), { .45f, Y, .93f }, { .06f, .05f, .06f }, Black);
		for (float Y : { -.13f, .13f }) Legs.Add(Add(TEXT("Cylinder"), { 0, Y, .12f }, { .06f, .06f, .26f }, FLinearColor(1.f, .4f, .02f)));
		return;
	}

	const bool bTall = Kind == EAnimal::Donkey;
	const float BodyZ = bTall ? .58f : .55f;
	const float Head = bTall ? .98f : .82f;
	const float HeadX = bTall ? .55f : .52f;
	Add(TEXT("Sphere"), { 0, 0, BodyZ }, { 1.05f, .48f, .48f }, S.Body);
	if (bTall)
	{
		Add(TEXT("Cylinder"), { .42f, 0, .8f }, { .2f, .18f, .5f }, S.Body, FRotator(-30, 0, 0));
		Add(TEXT("Cube"), { .33f, 0, .88f }, { .08f, .07f, .5f }, S.Accent, FRotator(-30, 0, 0));
	}
	Add(TEXT("Sphere"), { HeadX, 0, Head }, { .4f, .32f, .34f }, Kind == EAnimal::Sheep ? S.Accent : S.Body);
	Add(TEXT("Sphere"), { HeadX + .2f, 0, Head - .06f }, { .24f, .2f, .18f }, S.Accent);
	for (float Y : { -.13f, .13f })
	{
		Add(TEXT("Sphere"), { HeadX + .12f, Y, Head + .07f }, { .05f, .04f, .06f }, Black);
		Add(TEXT("Cone"), { HeadX - .06f, Y, Head + (bTall ? .28f : .2f) }, { .12f, .08f, bTall ? .36f : .18f }, Kind == EAnimal::Dog ? S.Body * .6f : S.Body);
	}
	if (Kind == EAnimal::Cow)
	{
		Add(TEXT("Sphere"), { -.15f, .14f, .65f }, { .4f, .24f, .28f }, S.Accent);
		Add(TEXT("Sphere"), { .18f, -.14f, .6f }, { .32f, .24f, .28f }, S.Accent);
	}
	if (Kind == EAnimal::Sheep)
	{
		for (int32 i = 0; i < 6; ++i) Add(TEXT("Sphere"), { -.38f + .15f * i, (i % 2 ? .1f : -.1f), .7f }, { .3f, .34f, .28f }, S.Body);
	}
	Add(TEXT("Cylinder"), { -.56f, 0, BodyZ + .08f }, { .07f, .07f, .32f }, S.Accent, FRotator(bTall ? -25 : 35, 0, 0));
	for (float X : { -.32f, .32f }) for (float Y : { -.15f, .15f })
	{
		Legs.Add(Add(TEXT("Cylinder"), { X, Y, .2f }, { .11f, .11f, .42f }, S.Body * .8f));
	}
}

void UAnimalVisual::Animate(float Speed, float RunSpeed, float DeltaTime)
{
	if (Skeletal)
	{
		UAnimSequence* Want = Speed < 10.f ? Idle : (Speed > RunSpeed * .65f && Run ? Run : Walk);
		if (Want && Want != Playing) { Skeletal->PlayAnimation(Want, true); Playing = Want; }
		return;
	}
	Phase += DeltaTime * FMath::Clamp(Speed / 35.f, 0.f, 22.f);
	const float Move = FMath::Clamp(Speed / 200.f, 0.f, 1.f);
	for (int32 i = 0; i < Legs.Num(); ++i)
	{
		const float Side = (i == 0 || i == 3) ? 1.f : -1.f;
		Legs[i]->SetRelativeRotation(FRotator(FMath::Sin(Phase) * 32.f * Side * Move, 0, 0));
	}
	SetRelativeLocation(FVector(0, 0, Floor + FMath::Abs(FMath::Sin(Phase)) * 5.f * Move));
}

// ---------------------------------------------------------------- Tumble

void FTumble::Start(const FVector& InSpeed)
{
	Speed = InSpeed;
	Spin = FMath::FRandRange(420.f, 700.f) * (FMath::RandBool() ? 1 : -1);
	bAir = true;
	Down = 0.f;
}

bool FTumble::Tick(AActor* Who, float Half, float Flat, float DeltaTime, bool bFloats)
{
	if (!IsActive()) return false;
	FVector At = Who->GetActorLocation();
	FRotator Turn = Who->GetActorRotation();
	if (bAir)
	{
		Speed.Z -= 1400.f * DeltaTime;
		At += Speed * DeltaTime;
		Turn.Roll += Spin * DeltaTime;
		const float Floor = OnGround(Who->GetWorld(), At, bFloats).Z + Flat;
		if (At.Z < Floor && Speed.Z < 0)
		{
			At.Z = Floor;
			if (Speed.Z < -350.f) Speed *= FVector(.55f, .55f, -.35f);
			else { bAir = false; Down = FMath::FRandRange(.6f, 1.1f); Turn = FRotator(0, Turn.Yaw, 90); }
		}
	}
	else if ((Down -= DeltaTime) <= 0)
	{
		Down = 0;
		At.Z += Half - Flat;
		Turn = FRotator(0, Turn.Yaw, 0);
	}
	Who->SetActorLocationAndRotation(At, Turn);
	return !IsActive();
}

// ---------------------------------------------------------------- Player

AFarmPlayer::AFarmPlayer()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0, 600, 0);
	GetCharacterMovement()->AirControl = .7f;
	// Walking into loose things nudges them, whatever they weigh. Ramming is in FarmChaos.cpp
	GetCharacterMovement()->bPushForceScaledToMass = true;
	GetCharacterMovement()->PushForceFactor = 2500.f;
	GetCharacterMovement()->InitialPushForceFactor = 0.f;
	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(RootComponent);
	Arm->bUsePawnControlRotation = true;
	Arm->bEnableCameraLag = true;
	Arm->CameraLagSpeed = 12.f;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm);
	Visual = CreateDefaultSubobject<UAnimalVisual>(TEXT("Visual"));
	Visual->SetupAttachment(RootComponent);
}

void AFarmPlayer::BeginPlay()
{
	Super::BeginPlay();
	Become(EAnimal::Donkey);
	if (Controller) Controller->SetControlRotation(FRotator(-18, 0, 0));
}

FVector AFarmPlayer::GetFeet() const
{
	return GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

bool AFarmPlayer::Become(EAnimal Kind, const FVector& Feet)
{
	const FAnimalSpec& S = GetAnimalSpec(Kind);
	const FVector NewLocation = Feet + FVector(0, 0, S.HalfHeight + 2.f);
	FCollisionQueryParams Query;
	Query.AddIgnoredActor(this);
	// Do not grow into a wall or a roof.
	if (Kind != Current && GetWorld()->OverlapAnyTestByObjectType(NewLocation, FQuat::Identity, FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllStaticObjects), // Loose things just get pushed aside
		FCollisionShape::MakeCapsule(S.Radius * .95f, S.HalfHeight * .98f), Query)) return false;

	Current = Kind;
	FlapsLeft = MaxFlaps;
	GetCapsuleComponent()->SetCapsuleSize(S.Radius, S.HalfHeight);
	SetActorLocation(NewLocation);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->JumpZVelocity = S.JumpZ;
	GetCharacterMovement()->GravityScale = 1.f;
	Arm->TargetArmLength = 260.f + S.HalfHeight * 3.2f;
	Arm->SetRelativeLocation(FVector(0, 0, S.HalfHeight * .8f));
	Visual->Setup(Kind);
	return true;
}

void AFarmPlayer::Stun(float Seconds, const FVector& Push)
{
	StunLeft = Seconds;
	GetCharacterMovement()->StopMovementImmediately();
	LaunchCharacter(Push, true, true);
}

void AFarmPlayer::JumpOrFlap()
{
	if (GetCharacterMovement()->IsMovingOnGround()) { Jump(); return; }
	if (Current == EAnimal::Rooster && FlapsLeft > 0)
	{
		--FlapsLeft;
		LaunchCharacter(FVector(0, 0, 430), false, true);
	}
}

void AFarmPlayer::UseAbility()
{
	if (AFarmGameMode* G = GetWorld()->GetAuthGameMode<AFarmGameMode>()) G->UseAbility(this);
}

void AFarmPlayer::ReadInput(float DeltaTime)
{
	APlayerController* PC = Cast<APlayerController>(Controller);
	if (!PC) return;
	AFarmGameMode* Game = GetWorld()->GetAuthGameMode<AFarmGameMode>();
	if (PC->WasInputKeyJustPressed(EKeys::Escape) && Game) Game->AskToQuit();
	if (PC->WasInputKeyJustPressed(EKeys::Tab) && Game) Game->bFullList = !Game->bFullList;
	float MX = 0, MY = 0;
	PC->GetInputMouseDelta(MX, MY);
	FRotator R = PC->GetControlRotation();
	R.Yaw += MX * 2.2f;
	R.Pitch = FMath::Clamp(FRotator::NormalizeAxis(R.Pitch) + MY * 2.2f, -65.f, 20.f);
	PC->SetControlRotation(R);

	// The left mouse button jumps too: many keyboards cannot send Space while two or three other keys are held, but the mouse always gets through
	const bool bSpace = PC->IsInputKeyDown(EKeys::SpaceBar) || IsSpaceHeldOnKeyboard(), bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const bool bJump = (bSpace && !bSpaceHeld) || bClick;
	bSpaceHeld = bSpace;
	// Kept in the log: shows what the keyboard really reported when a jump goes missing
	if (bJump) UE_LOG(LogTemp, Display, TEXT("KEYS %s (game %d, windows %d) shift %d w %d a %d s %d d %d ground %d speed %.0f"), bClick ? TEXT("click") : TEXT("space"), PC->IsInputKeyDown(EKeys::SpaceBar), IsSpaceHeldOnKeyboard(), PC->IsInputKeyDown(EKeys::LeftShift), PC->IsInputKeyDown(EKeys::W), PC->IsInputKeyDown(EKeys::A), PC->IsInputKeyDown(EKeys::S), PC->IsInputKeyDown(EKeys::D), GetCharacterMovement()->IsMovingOnGround(), GetVelocity().Size2D());
	if (Game && Game->LocksInput())
	{
		if (PC->WasInputKeyJustPressed(EKeys::E)) UseAbility();
		return;
	}
	if ((StunLeft -= DeltaTime) > 0) return;
	auto Down = [PC](FKey A, FKey B) { return PC->IsInputKeyDown(A) || PC->IsInputKeyDown(B) ? 1.f : 0.f; };
	const FRotationMatrix Yaw(FRotator(0, R.Yaw, 0));
	AddMovementInput(Yaw.GetUnitAxis(EAxis::X), Down(EKeys::W, EKeys::Up) - Down(EKeys::S, EKeys::Down));
	AddMovementInput(Yaw.GetUnitAxis(EAxis::Y), Down(EKeys::D, EKeys::Right) - Down(EKeys::A, EKeys::Left));

	const FAnimalSpec& S = GetAnimalSpec(Current);
	// W twice and hold: runs until W is let go. Some keyboards cannot send Shift, W and Space together
	SinceForward += DeltaTime;
	const bool bForward = Down(EKeys::W, EKeys::Up) > 0; // Followed here, because "just pressed" can be seen twice for one press
	if (bForward && !bForwardHeld)
	{
		bDash = SinceForward < .3f;
		UE_LOG(LogTemp, Display, TEXT("KEYS forward, %.2f s after the last one%s"), SinceForward, bDash ? TEXT(", runs") : TEXT(""));
		SinceForward = 0;
	}
	bForwardHeld = bForward;
	if (!bForward) bDash = false;
	GetCharacterMovement()->MaxWalkSpeed = bDash || Down(EKeys::LeftShift, EKeys::RightShift) > 0 || PC->IsInputKeyDown(EKeys::RightMouseButton) || bAlwaysRun ? S.Run : S.Walk;
	// A press just before landing, or just after a bump threw the animal off the ground, still counts
	OffGround = GetCharacterMovement()->IsMovingOnGround() ? 0.f : OffGround + DeltaTime;
	if (SinceJump < .1f && SinceJump + DeltaTime >= .1f) UE_LOG(LogTemp, Display, TEXT("KEYS jumped, rising %.0f cm/s at %.0f"), GetVelocity().Z, GetVelocity().Size2D());
	SinceJump += DeltaTime;
	if (bJump) JumpWanted = .25f;
	if (JumpWanted > 0)
	{
		const bool bGround = OffGround == 0, bJustLeft = OffGround < .25f && SinceJump > .5f;
		if (bGround) Jump();
		else if (bJustLeft) LaunchCharacter(FVector(0, 0, S.JumpZ), false, true);
		else if (bJump && Current == EAnimal::Rooster) JumpOrFlap();
		if (bGround || bJustLeft) SinceJump = 0;
		JumpWanted = bGround || bJustLeft || Current == EAnimal::Rooster ? 0.f : JumpWanted - DeltaTime;
	}
	// Letting go must not call StopJumping: a tap just before landing would cancel the jump it asked for. The engine clears it after the jump
	if (PC->WasInputKeyJustPressed(EKeys::E)) UseAbility();
	const FKey Keys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
	for (int32 i = 0; i < 4; ++i)
	{
		if (!PC->WasInputKeyJustPressed(Keys[i])) continue;
		if (Game) Game->SwitchTo(this, static_cast<EAnimal>(i));
	}
}

void AFarmPlayer::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	ReadInput(DeltaTime);
	const float Half = GetAnimalSpec(Current).HalfHeight;
	Arm->TargetArmLength = FMath::FInterpTo(Arm->TargetArmLength, 260.f + Half * 3.2f + Riders * 55.f, DeltaTime, 4.f);
	Arm->SetRelativeLocation(FVector(0, 0, FMath::FInterpTo(Arm->GetRelativeLocation().Z, Half * .8f + Riders * 22.f, DeltaTime, 4.f)));
	const float Now = GetWorld()->GetTimeSeconds();
	Rattle *= FMath::Exp(-6 * DeltaTime);
	Arm->SocketOffset = FVector(0, FMath::Sin(Now * 71), FMath::Sin(Now * 93)) * Rattle * 16;
	Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, GetVelocity().Size2D() > 650 ? 98.f : 90.f, DeltaTime, 5.f)); // Feels faster
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (M->IsMovingOnGround()) FlapsLeft = MaxFlaps;
	// The rooster drifts down gently.
	M->GravityScale = Current == EAnimal::Rooster && M->IsFalling() && GetVelocity().Z < 0 ? .3f : 1.f;
	// The pack has no flying clip; its run cycle reads well as frantic flapping.
	const bool bFlapping = Current == EAnimal::Rooster && M->IsFalling();
	Visual->Animate(bFlapping ? GetAnimalSpec(Current).Run : GetVelocity().Size2D(), GetAnimalSpec(Current).Run, DeltaTime);
	if (GetActorLocation().Z < -1500.f) TeleportTo(OnGround(GetWorld(), FVector::ZeroVector) + FVector(0, 0, 100), FRotator::ZeroRotator);
}

// ---------------------------------------------------------------- Critter

AFarmCritter::AFarmCritter()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Visual = CreateDefaultSubobject<UAnimalVisual>(TEXT("Visual"));
	Visual->SetupAttachment(RootComponent);
}

void AFarmCritter::Init(EAnimal InKind, float InRoam)
{
	Kind = InKind;
	Quiet = FMath::FRandRange(4.f, 40.f);
	Home = Goal = OnGround(GetWorld(), GetActorLocation(), Kind == EAnimal::Duck) + FVector(0, 0, GetAnimalSpec(Kind).HalfHeight);
	SetActorLocation(Home);
	Roam = InRoam;
	Speed = GetAnimalSpec(Kind).Walk;
	Wait = FMath::FRandRange(0.f, 3.f);
	Visual->Setup(Kind);
}

void AFarmCritter::Flee(const FVector& From)
{
	const FVector Away = (GetActorLocation() - From).GetSafeNormal2D();
	Goal = GetActorLocation() + Away * FMath::FRandRange(500.f, 900.f);
	Wait = 0.f;
	Panic = 3.f;
}

void AFarmCritter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Tumble.IsActive())
	{
		const FVector Before = GetActorLocation();
		if (Tumble.Tick(this, GetAnimalSpec(Kind).HalfHeight, GetAnimalSpec(Kind).HalfHeight * .55f, DeltaTime, Kind == EAnimal::Duck)) Flee(Before - GetActorForwardVector() * 100);
		Visual->Animate(300.f, 300.f, DeltaTime);
		return;
	}
	Panic -= DeltaTime;
	const float Hurry = Panic > 0 ? 4.f : 1.f;
	const FVector To = Goal - GetActorLocation();
	float Moving = 0.f;
	if (Wait > 0.f) Wait -= DeltaTime;
	else if (To.Size2D() < 15.f)
	{
		Wait = FMath::FRandRange(1.f, 5.f);
		const FVector2D P = FMath::RandPointInCircle(Roam);
		Goal = Home + FVector(P.X, P.Y, 0);
	}
	else
	{
		Moving = Speed * Hurry;
		const FVector Next = OnGround(GetWorld(), GetActorLocation() + To.GetSafeNormal2D() * Speed * Hurry * DeltaTime, Kind == EAnimal::Duck);
		SetActorLocation(Next + FVector(0, 0, GetAnimalSpec(Kind).HalfHeight));
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, To.Rotation().Yaw, 0), DeltaTime, 4.f));
	}
	if ((Quiet -= DeltaTime) < 0)
	{
		static double LastCall = 0; // One voice at a time, never a choir
		const double Now = FPlatformTime::Seconds();
		const bool bMyTurn = Now - LastCall > 6;
		Quiet = bMyTurn ? FMath::FRandRange(40.f, 100.f) : FMath::FRandRange(6.f, 20.f);
		if (bMyTurn)
		{
			LastCall = Now;
			Call(GetWorld(), Kind, GetActorLocation(), .5f);
		}
	}
	Visual->Animate(Moving, 300.f, DeltaTime);
}

void AFarmCritter::CallTo(const FVector& Spot)
{
	const FVector2D P = FMath::RandPointInCircle(160.f);
	Goal = FVector(Spot.X + P.X, Spot.Y + P.Y, Home.Z);
	Wait = 0.f;
}

// ---------------------------------------------------------------- Buddy

AFarmBuddy::AFarmBuddy()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Visual = CreateDefaultSubobject<UAnimalVisual>(TEXT("Visual"));
	Visual->SetupAttachment(RootComponent);
	Note = CreateDefaultSubobject<USceneComponent>(TEXT("Note"));
	Note->SetupAttachment(RootComponent);
}

void AFarmBuddy::Init(EAnimal InKind, const FVector& Feet)
{
	Kind = InKind;
	Mount = 0.f;
	SetActorScale3D(FVector(Size));
	SetActorLocation(Feet + FVector(0, 0, GetAnimalSpec(Kind).HalfHeight * Size));
	Visual->Setup(Kind);
	Speed = 0.f;
	if (!bJoined && !bQuiet && Note->GetNumChildrenComponents() == 0)
	{
		// A little music note floats over animals who would like to join the band.
		const FLinearColor Yellow(1.f, .7f, .05f);
		AddShape(this, Note, TEXT("Sphere"), FVector(0, 0, 0), FVector(16, 24, 18), Yellow);
		AddShape(this, Note, TEXT("Cylinder"), FVector(0, 10, 24), FVector(4, 4, 50), Yellow);
		AddShape(this, Note, TEXT("Cube"), FVector(0, 18, 44), FVector(4, 20, 8), Yellow, FRotator(0, 0, 25));
	}
}

void AFarmBuddy::Join()
{
	bJoined = true;
	Note->SetVisibility(false, true);
}

FVector AFarmBuddy::GetFeet() const { return GetActorLocation() - FVector(0, 0, GetAnimalSpec(Kind).HalfHeight * Size); }

void AFarmBuddy::PlaceAt(const FVector& Feet, const FRotator& Facing)
{
	Speed = 0.f;
	SetActorLocationAndRotation(Feet + FVector(0, 0, GetAnimalSpec(Kind).HalfHeight * Size), Facing);
}

void AFarmBuddy::RideAt(const FVector& Seat, const FRotator& Facing, float DeltaTime)
{
	if (Mount <= 0) MountFrom = GetFeet();
	Mount = FMath::Min(1.f, Mount + DeltaTime * 2.8f);
	PlaceAt(FMath::Lerp(MountFrom, Seat, Mount) + FVector(0, 0, FMath::Sin(Mount * PI) * 110), Facing);
}

void AFarmBuddy::FollowTo(const FVector& Spot, float DeltaTime)
{
	const float Half = GetAnimalSpec(Kind).HalfHeight * Size;
	const FVector Goal = Spot + FVector(0, 0, Half);
	const FVector To = Goal - GetActorLocation();
	Speed = 0.f;
	// Too high to hop up: wait below until the player comes back down.
	if ((To.Z > 130.f + To.Size2D() && !bGoingHome) || To.Size2D() < 12.f)
	{
		if (To.Z < 0.f) AddActorWorldOffset(FVector(0, 0, FMath::Max(To.Z, -500.f * DeltaTime)));
		return;
	}
	Speed = FMath::Min(FMath::Max(120.f, To.Size2D() * 3.f), 1400.f);
	const FVector Step = To.GetSafeNormal2D() * FMath::Min(Speed * DeltaTime, To.Size2D());
	FVector Next = GetActorLocation() + Step + FVector(0, 0, FMath::Clamp(To.Z, -900.f * DeltaTime, 900.f * DeltaTime));
	const float Land = OnGround(GetWorld(), Next, Kind == EAnimal::Duck).Z + Half;
	Next.Z = bGoingHome ? Land : FMath::Max<float>(Next.Z, Land); // Never through a hillside
	SetActorLocation(Next);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, To.Rotation().Yaw, 0), DeltaTime, 8.f));
}

void AFarmBuddy::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	if (Tumble.IsActive()) { Mount = 0.f; Speed = 600.f; Tumble.Tick(this, GetAnimalSpec(Kind).HalfHeight * Size, GetAnimalSpec(Kind).HalfHeight * Size * .55f, DeltaTime); }
	Visual->Animate(Speed, 600.f, DeltaTime);
	Note->SetRelativeLocation(FVector(0, 0, GetAnimalSpec(Kind).HalfHeight + 60 + FMath::Sin(Age * 3) * 8));
}
