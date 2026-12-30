#include "FarmGame.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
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
	if (Blades) Blades->AddLocalRotation(FRotator(0, 0, 35 * DeltaTime));
}

bool AFarmWorld::Prop(const FString& Name, FVector At, float Yaw, FVector Scale)
{
	// Plain components on purpose: the pack's materials do not support instanced meshes and would turn grey.
	UStaticMeshComponent* C = AddProp(this, RootComponent, Name, At, FRotator(0, Yaw, 0), Scale);
	PropCount += C != nullptr;
	return C != nullptr;
}

void AFarmWorld::Bales(FVector Center, FVector Size, float Yaw)
{
	UStaticMeshComponent* Solid = AddShape(this, RootComponent, TEXT("Cube"), Center, Size, FLinearColor(.8f, .55f, .13f), FRotator(0, Yaw, 0), true);
	const FVector Bale(206, 118, 105);
	const FIntVector N(FMath::Max(1, FMath::RoundToInt(Size.X / Bale.X)), FMath::Max(1, FMath::RoundToInt(Size.Y / Bale.Y)), FMath::Max(1, FMath::RoundToInt(Size.Z / Bale.Z)));
	const FVector Cell(Size.X / N.X, Size.Y / N.Y, Size.Z / N.Z);
	for (int32 X = 0; X < N.X; ++X) for (int32 Y = 0; Y < N.Y; ++Y) for (int32 Z = 0; Z < N.Z; ++Z)
	{
		const FVector Local = FVector((X + .5f) * Cell.X, (Y + .5f) * Cell.Y, Z * Cell.Z) - Size / 2;
		if (Prop(TEXT("Hay_02"), Center + FRotator(0, Yaw, 0).RotateVector(Local), Yaw + ((X + Y + Z) % 2 ? 180 : 0), Cell / Bale)) Solid->SetVisibility(false);
	}
}

void AFarmWorld::Fence(FVector2D From, FVector2D To)
{
	const FLinearColor White(.8f, .76f, .66f);
	const FVector2D D = To - From;
	const float Len = D.Size();
	const FRotator R(0, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 0);
	const FVector2D Mid = (From + To) / 2;
	UStaticMeshComponent* Solid = AddShape(this, RootComponent, TEXT("Cube"), FVector(Mid.X, Mid.Y, 50), FVector(Len, 12, 100), White, R, true);
	const int32 N = FMath::Max(1, FMath::RoundToInt(Len / 295.f));
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D P = From + D * ((i + .5f) / N);
		if (Prop(TEXT("Fence_C_01"), FVector(P.X, P.Y, 0), R.Yaw, FVector(Len / N / 295.f, 1, 1))) Solid->SetVisibility(false);
	}
}

void AFarmWorld::Tree(FVector2D At, float Size, const TCHAR* Name)
{
	UStaticMeshComponent* Trunk = AddShape(this, RootComponent, TEXT("Cylinder"), FVector(At.X, At.Y, 150 * Size), FVector(42, 42, 300) * Size, FLinearColor(.22f, .1f, .04f), FRotator::ZeroRotator, true);
	if (Prop(Name, FVector(At.X, At.Y, 0), At.X + At.Y, FVector(Size))) { Trunk->SetVisibility(false); return; }
	AddShape(this, RootComponent, TEXT("Sphere"), FVector(At.X, At.Y, 390 * Size), FVector(330, 330, 300) * Size, FLinearColor(.12f, .34f, .05f));
}

void AFarmWorld::OpenBarn()
{
	for (UStaticMeshComponent* C : BarnDoor) C->DestroyComponent();
	BarnDoor.Reset();
	bBarnOpen = true;
}

void AFarmWorld::Build()
{
	USceneComponent* Root = RootComponent;
	auto Box = [&](FVector L, FVector S, FLinearColor C, FRotator R = FRotator::ZeroRotator) { return AddShape(this, Root, TEXT("Cube"), L, S, C, R, true); };
	auto Deco = [&](const TCHAR* Shape, FVector L, FVector S, FLinearColor C) { return AddShape(this, Root, Shape, L, S, C); };
	auto Can = [&](FVector L, FVector S, FLinearColor C) { return AddShape(this, Root, TEXT("Cylinder"), L, S, C, FRotator::ZeroRotator, true); };

	// Light and sky
	UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(this);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetupAttachment(Root);
	Sun->SetRelativeRotation(FRotator(-42, 35, 0));
	Sun->SetIntensity(4.f);
	Sun->SetLightColor(FLinearColor(1.f, .92f, .78f));
	Sun->bAtmosphereSunLight = true;
	Sun->RegisterComponent();
	USkyAtmosphereComponent* Sky = NewObject<USkyAtmosphereComponent>(this);
	Sky->SetupAttachment(Root);
	Sky->RegisterComponent();
	USkyLightComponent* Ambient = NewObject<USkyLightComponent>(this);
	Ambient->SetMobility(EComponentMobility::Movable);
	Ambient->SetupAttachment(Root);
	Ambient->bRealTimeCapture = true;
	Ambient->RegisterComponent();
	UExponentialHeightFogComponent* Fog = NewObject<UExponentialHeightFogComponent>(this);
	Fog->SetupAttachment(Root);
	Fog->SetFogDensity(.008f);
	Fog->SetFogInscatteringColor(FLinearColor(.42f, .62f, .85f)); // Without this the horizon is a dark band
	Fog->RegisterComponent();

	// Painted sky; without the pack the plain atmosphere above stays visible
	UMaterialInterface* SkyPaint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RabbitHoleStudio/StylizedSkies/Materials/MI_Sky_ClearNoon.MI_Sky_ClearNoon"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* Dome = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (SkyPaint && Dome)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(Root);
		C->SetStaticMesh(Dome);
		C->SetMaterial(0, SkyPaint);
		C->SetRelativeScale3D(FVector(400));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->RegisterComponent();
		Ambient->SetIntensity(.4f); // The painted sky is much brighter than the plain one and would wash out the colours
		bPaintedSky = true;
	}

	// Ground, paths, border
	Box(FVector(0, 0, -50), FVector(300000, 300000, 100), FLinearColor(.16f, .36f, .06f));
	Deco(TEXT("Cube"), FVector(0, 0, 0), FVector(9600, 320, 4), FLinearColor(.5f, .34f, .17f));
	Deco(TEXT("Cube"), FVector(0, 0, 0), FVector(320, 9600, 5), FLinearColor(.5f, .34f, .17f));
	const float E = 5000;
	Fence({ -E, -E }, { E, -E }); Fence({ E, -E }, { E, E }); Fence({ E, E }, { -E, E }); Fence({ -E, E }, { -E, -E });
	// Invisible edge just outside the fence keeps every animal on the farm.
	for (int32 i = 0; i < 4; ++i)
	{
		const FRotator R(0, 90.f * i, 0);
		Box(R.RotateVector(FVector(E + 60, 0, 1500)), FVector(20, 2 * E + 200, 3000), FLinearColor::White, R)->SetVisibility(false);
	}

	// Barn (north-east), open at the front
	const FLinearColor Red(.5f, .045f, .03f), Trim(.85f, .82f, .74f), Roof(.17f, .13f, .12f);
	const FVector B(3000, 2600, 0);
	Box(B + FVector(700, 0, 220), FVector(30, 1200, 440), Red);
	Box(B + FVector(0, 600, 220), FVector(1400, 30, 440), Red);
	Box(B + FVector(0, -600, 220), FVector(1400, 30, 440), Red);
	Box(B + FVector(-700, 430, 220), FVector(30, 340, 440), Red);
	Box(B + FVector(-700, -430, 220), FVector(30, 340, 440), Red);
	Box(B + FVector(-700, 0, 410), FVector(34, 540, 60), Trim);
	// Double door, shut until the farmer has the key again
	for (float S : { -1.f, 1.f })
	{
		BarnDoor.Add(Box(B + FVector(-700, 131 * S, 190), FVector(24, 256, 380), Red * 1.25f));
		for (float A : { -1.f, 1.f }) BarnDoor.Add(AddShape(this, Root, TEXT("Cube"), B + FVector(-714, 131 * S, 190), FVector(6, 22, 440), Trim, FRotator(0, 0, 33 * A)));
	}
	BarnDoor.Add(AddShape(this, Root, TEXT("Cube"), B + FVector(-720, 0, 175), FVector(16, 40, 50), FLinearColor(1.f, .6f, .05f)));
	for (float S : { -1.f, 1.f }) Box(B + FVector(0, 320 * S, 610), FVector(1560, 800, 30), Roof, FRotator(0, 0, 30 * S));

	// Silo and water tower (chicken spots)
	Can(FVector(3000, 1300, 300), FVector(420, 420, 600), FLinearColor(.55f, .58f, .6f));
	Can(FVector(3000, 1300, 605), FVector(450, 450, 14), Red);
	for (float X : { -110.f, 110.f }) for (float Y : { -110.f, 110.f }) Box(FVector(-3300 + X, 1500 + Y, 170), FVector(24, 24, 340), FLinearColor(.25f, .12f, .05f));
	Can(FVector(-3300, 1500, 440), FVector(380, 380, 220), FLinearColor(.35f, .17f, .06f));

	// Hay
	Bales(FVector(1500, -3000, 130), FVector(600, 600, 260)); // First ledge is higher than any jump, so only the rooster gets up
	Bales(FVector(1500, -3000, 345), FVector(400, 400, 170));
	Bales(FVector(1500, -3000, 515), FVector(220, 220, 170));
	for (FVector2D P : { FVector2D(2050, 2050), FVector2D(700, 1100), FVector2D(-900, -1500), FVector2D(3900, -1000) }) Bales(FVector(P.X, P.Y, 52), FVector(206, 118, 104), P.X * .07f);
	for (FVector P : { FVector(-1950, 1000, 0), FVector(2150, 3500, 0), FVector(1100, -2600, 0) }) Prop(TEXT("Hay_01"), P, P.X);

	// Windmill
	Can(FVector(-3500, 3500, 350), FVector(300, 300, 700), Trim);
	Can(FVector(-3500, 3500, 420), FVector(480, 480, 24), FLinearColor(.35f, .17f, .06f)); // Balcony
	Deco(TEXT("Cone"), FVector(-3500, 3500, 770), FVector(380, 380, 180), Red);
	Blades = NewObject<USceneComponent>(this);
	Blades->SetupAttachment(Root);
	Blades->SetRelativeLocation(FVector(-3320, 3500, 640));
	Blades->RegisterComponent();
	for (int32 i = 0; i < 4; ++i)
	{
		const FRotator R(0, 0, 90.f * i);
		AddShape(this, Blades, TEXT("Cube"), R.RotateVector(FVector(0, 0, 230)), FVector(10, 80, 420), FLinearColor(.7f, .62f, .48f), R);
	}

	// Pond
	Deco(TEXT("Cylinder"), FVector(-2900, -2700, 1), FVector(2300, 1900, 6), FLinearColor(.5f, .4f, .22f));
	UStaticMeshComponent* Water = Deco(TEXT("Cylinder"), FVector(-2900, -2700, 3), FVector(2050, 1650, 8), FLinearColor(.05f, .3f, .5f));
	if (UMaterialInterface* Lake = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/SphereXWater/Materials/Presets/MI_SxWater_Lake_ClearMountain.MI_SxWater_Lake_ClearMountain"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		// The pond is only centimetres deep and the disc has few vertices, so no swell and a very short depth range
		UMaterialInstanceDynamic* M = Water->CreateDynamicMaterialInstance(0, Lake);
		M->SetScalarParameterValue(TEXT("WaveHeight"), 0);
		M->SetScalarParameterValue(TEXT("DepthRange"), 6);
		M->SetScalarParameterValue(TEXT("FoamDistance"), 1);
		M->SetScalarParameterValue(TEXT("Reflection"), .3f);
		Water->SetCastShadow(false);
		bRealWater = true;
	}

	// Vegetable field
	Deco(TEXT("Cube"), FVector(3000, -2900, 1), FVector(2000, 2200, 6), FLinearColor(.2f, .09f, .03f));
	for (int32 X = 0; X < 7; ++X) for (int32 Y = 0; Y < 9; ++Y)
	{
		const FVector P(2160 + X * 280, -3860 + Y * 240, 0);
		if ((X + Y) % 2) { if (!Prop(TEXT("Pumpkin_01"), P, X * 70 + Y * 31, FVector(1.5f + .2f * (X % 3)))) Deco(TEXT("Sphere"), P + FVector(0, 0, 28), FVector(75, 75, 62), FLinearColor(.95f, .3f, .02f)); }
		else if (!Prop(TEXT("Forest_Grass_01"), P, X * 50 + Y * 77, FVector(1.1f))) Deco(TEXT("Cone"), P + FVector(0, 0, 40), FVector(55, 55, 80), FLinearColor(.1f, .45f, .06f));
	}

	// Pasture with a gate on the path side
	Fence({ -2200, 600 }, { -600, 600 }); Fence({ -2200, 600 }, { -2200, 2600 });
	Fence({ -2200, 2600 }, { -600, 2600 }); Fence({ -600, 2600 }, { -600, 1900 }); Fence({ -600, 600 }, { -600, 1300 });

	// Woods around the farm, the same every time
	FRandomStream Rand(7);
	const TCHAR* Woods[] = { TEXT("Forest_Tree_01"), TEXT("Pine_01"), TEXT("Forest_Tree_02"), TEXT("Farm_Tree_01"), TEXT("Pine_02"), TEXT("Forest_Tree_03") };
	for (int32 i = 0; i < 130; ++i)
	{
		// Just outside the square fence, in a few loose rows
		const float Along = Rand.FRandRange(-6800, 6800), Out = Rand.FRandRange(5500, 7600);
		const FVector2D P = i % 4 == 0 ? FVector2D(Along, Out) : i % 4 == 1 ? FVector2D(Along, -Out) : i % 4 == 2 ? FVector2D(Out, Along) : FVector2D(-Out, Along);
		Tree(P, Rand.FRandRange(.9f, 1.4f), Woods[i % 6]);
	}
	const FVector2D Orchard[] = { { 700, 3900 }, { 1400, 4300 }, { -1500, 4000 }, { -4300, 300 }, { -1000, -4200 }, { 4400, 600 }, { -1300, -900 } };
	for (int32 i = 0; i < 7; ++i) Tree(Orchard[i], 1.4f, i % 3 == 0 ? TEXT("Farm_Tree_03") : i % 3 == 1 ? TEXT("Farm_Tree_02") : TEXT("Farm_Tree_01"));

	// Odds and ends that make it look lived in; the big ones block the way
	auto Solid = [&](const TCHAR* Name, FVector At, float Yaw, FVector Size) { if (Prop(Name, At, Yaw)) Box(At + FVector(0, 0, Size.Z / 2), Size, FLinearColor::White, FRotator(0, Yaw, 0))->SetVisibility(false); };
	Solid(TEXT("Chicken_Coop_01"), FVector(1750, 1150, 0), 90, FVector(180, 180, 200));
	Solid(TEXT("Dray_01"), FVector(1500, -2150, 5), 60, FVector(170, 220, 70));
	Solid(TEXT("Firewood_01"), FVector(2050, 3900, 0), 20, FVector(150, 70, 60));
	Solid(TEXT("Feeder_01"), FVector(-1500, 2350, 0), 0, FVector(150, 80, 50));
	Solid(TEXT("Drinker_01"), FVector(-1950, 1600, 30), 90, FVector(60, 180, 40));
	Solid(TEXT("Stump_01"), FVector(-3900, -400, 0), 40, FVector(120, 120, 90));
	Solid(TEXT("Log_01"), FVector(-700, -3900, 10), 70, FVector(50, 220, 40));
	for (FVector P : { FVector(2180, 3250, 0), FVector(2110, 3320, 0), FVector(-3150, 3650, 0), FVector(3350, 1050, 0) }) Solid(TEXT("Barrel_01"), P, P.Y, FVector(60, 60, 62));
	for (FVector P : { FVector(1850, -1850, 0), FVector(-1850, 1720, 0), FVector(1950, 1350, 0) }) Prop(TEXT("Pail_01"), P, P.X);

	// Pond life
	const FVector Pond(-2900, -2700, 0);
	for (int32 i = 0; i < 26; ++i)
	{
		const float A = i * 2 * PI / 26 + Rand.FRandRange(-.08f, .08f);
		if (i % 13 < 3) continue; // Leave places to walk in
		Prop(i % 2 ? TEXT("Reed_01") : TEXT("Reed_02"), Pond + FVector(FMath::Cos(A) * 1060, FMath::Sin(A) * 860, 0), i * 47, FVector(Rand.FRandRange(.7f, 1.f)));
	}
	for (int32 i = 0; i < 16; ++i)
	{
		const float A = Rand.FRandRange(0, 2 * PI), R = Rand.FRandRange(.25f, .85f);
		Prop(TEXT("Water_Lilly_01"), Pond + FVector(FMath::Cos(A) * 1000 * R, FMath::Sin(A) * 800 * R, 7), i * 71, FVector(Rand.FRandRange(.8f, 1.5f)));
	}

	// Meadow: grass, flowers, bushes and mushrooms away from paths, water and buildings
	auto Free = [](const FVector& P)
	{
		return FMath::Abs(P.X) > 230 && FMath::Abs(P.Y) > 230 && FVector2D((P.X + 2900) / 1250, (P.Y + 2700) / 1050).Size() > 1 &&
			!(P.X > 1900 && P.Y < -1700 && P.Y > -4100 && P.X < 4100) && !(P.X > 1250 && P.X < 3900 && P.Y > 1900 && P.Y < 3400) &&
			FVector2D(P.X - 1500, P.Y + 3000).Size() > 480 && FVector2D(P.X - 3000, P.Y - 1300).Size() > 280 && FVector2D(P.X + 3500, P.Y - 3500).Size() > 330;
	};
	for (int32 i = 0; i < 1100; ++i)
	{
		const FVector P(Rand.FRandRange(-4900, 4900), Rand.FRandRange(-4900, 4900), 0);
		const float Yaw = Rand.FRandRange(0, 360), Scale = Rand.FRandRange(.6f, 1.1f);
		if (!Free(P)) continue;
		const TCHAR* Name = i % 40 == 0 ? TEXT("Mushroom_01") : i % 5 == 0 ? TEXT("Flower_01") : i % 5 == 1 ? TEXT("Flower_02") : i % 10 == 2 ? TEXT("Flower_03") : i % 2 ? TEXT("Forest_Grass_01") : TEXT("Forest_Grass_02");
		Prop(Name, P, Yaw, FVector(Scale));
	}
	for (int32 i = 0; i < 90; ++i)
	{
		const float Along = Rand.FRandRange(-4800, 4800), In = Rand.FRandRange(4650, 4850);
		Prop(i % 2 ? TEXT("Forest_Bush_01") : TEXT("Forest_Bush_02"), i % 4 == 0 ? FVector(Along, In, 0) : i % 4 == 1 ? FVector(Along, -In, 0) : i % 4 == 2 ? FVector(In, Along, 0) : FVector(-In, Along, 0), Along, FVector(Rand.FRandRange(.8f, 1.3f)));
	}

	struct FHerd { EAnimal Kind; FVector2D At; float Roam; int32 Count; };
	for (const FHerd& H : { FHerd{ EAnimal::Cow, { -1400, 1300 }, 350, 2 }, FHerd{ EAnimal::Sheep, { -1400, 2000 }, 400, 4 },
		FHerd{ EAnimal::Duck, { -2900, -2700 }, 650, 4 }, FHerd{ EAnimal::Hen, { 1900, 1500 }, 380, 3 } })
	{
		for (int32 i = 0; i < H.Count; ++i)
		{
			const FVector At(H.At.X + Rand.FRandRange(-200, 200), H.At.Y + Rand.FRandRange(-200, 200), 0);
			GetWorld()->SpawnActor<AFarmCritter>(At, FRotator(0, Rand.FRandRange(0, 360), 0))->Init(H.Kind, H.Roam);
		}
	}
}

// ---------------------------------------------------------------- Game mode

AFarmGameMode::AFarmGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AFarmPlayer::StaticClass();
}

void AFarmGameMode::StartPlay()
{
	Farm = GetWorld()->SpawnActor<AFarmWorld>();
	Farm->Build();
	Music = NewObject<UFarmMusic>(this);
	Music->Start(GetWorld());
	const FLinearColor Gold(1.f, .62f, .04f), Ruby(.95f, .03f, .1f), Sapphire(.05f, .25f, 1.f), Emerald(.02f, .8f, .25f);
	AddTreasure(EHide::Open, { 3350, 2600, 0 }, TEXT("헛간의 황금 편자"), Gold);
	AddTreasure(EHide::Open, { -1950, 2350, 0 }, TEXT("양치기의 은방울"), Sapphire);
	AddTreasure(EHide::Open, { -2900, -2700, 0 }, TEXT("연못의 푸른 진주"), Sapphire);
	AddTreasure(EHide::High, { 3000, 1300, 612 }, TEXT("사일로 꼭대기의 루비"), Ruby);
	AddTreasure(EHide::High, { -3700, 3500, 432 }, TEXT("풍차 난간의 에메랄드"), Emerald);
	AddTreasure(EHide::High, { 1500, -3000, 600 }, TEXT("건초더미 위 황금 달걀"), Gold);
	AddTreasure(EHide::Buried, { 3850, -3950, 0 }, TEXT("밭에 묻힌 옛날 동전"), Gold);
	AddTreasure(EHide::Buried, { -4300, 800, 0 }, TEXT("나무 밑의 보물 상자"), Emerald);
	AddTreasure(EHide::Buried, { 900, 4100, 0 }, TEXT("숲가의 전설의 송로버섯"), Ruby);
	AddTreasure(EHide::Crate, { 2600, 2950, 0 }, TEXT("상자 속 왕관"), Gold);
	AddTreasure(EHide::Crate, { -3500, 3000, 0 }, TEXT("풍차지기의 회중시계"), Sapphire);
	AddTreasure(EHide::Crate, { -1000, -3600, 0 }, TEXT("해적의 루비 목걸이"), Ruby);
	AddTreasure(EHide::Tree, { -1670, 4000, 0 }, TEXT("까치가 숨긴 은반지"), Sapphire);
	AddTreasure(EHide::Tree, { 4230, 600, 0 }, TEXT("나무에 걸린 금목걸이"), Gold);
	AddTreasure(EHide::Tree, { -1470, -900, 0 }, TEXT("바람이 데려온 초록 브로치"), Emerald);
	Total = Treasures.Num();
	// Things the neighbours are missing
	AddTreasure(EHide::Buried, { 2700, -2500, 0 }, TEXT("헛간 열쇠"), Gold)->MakeItem(EItem::Key);
	AddTreasure(EHide::High, { -3300, 1500, 550 }, TEXT("풍차지기의 밀짚모자"), Gold)->MakeItem(EItem::Hat);
	AddTreasure(EHide::Crate, { 450, 3350, 0 }, TEXT("젖소의 방울"), Gold)->MakeItem(EItem::Bell);
	Story = GetWorld()->SpawnActor<AFarmStory>();
	Story->Setup(this);
	struct FMeet { EAnimal Kind; FVector At; float Yaw; };
	for (const FMeet& M : { FMeet{ EAnimal::Dog, { 1950, 2300, 0 }, 200 }, FMeet{ EAnimal::Cat, { -1050, -1100, 0 }, 40 }, FMeet{ EAnimal::Rooster, { 2650, 850, 0 }, 210 } })
	{
		AFarmBuddy* B = GetWorld()->SpawnActor<AFarmBuddy>(M.At, FRotator(0, M.Yaw, 0));
		B->Init(M.Kind, M.At);
		Buddies.Add(B);
	}

	Super::StartPlay();
	if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) P->SetActorLocation(FVector(-300, 0, 120));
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
	EHide Kind;
	switch (P->GetKind())
	{
	case EAnimal::Donkey: Kind = EHide::Crate; break;
	case EAnimal::Dog: Kind = EHide::Buried; break;
	case EAnimal::Cat: Kind = EHide::Tree; break;
	default: return nullptr;
	}
	AFarmTreasure* T = Nearest(P->GetActorLocation(), [Kind](const AFarmTreasure* X) { return X->Hide == Kind && !X->bRevealed; });
	return T && FVector::Dist2D(P->GetActorLocation(), T->GetActorLocation()) < 260 ? T : nullptr;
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
		if (B->bJoined && Dot > BestDot && FVector::Dist(P->GetActorLocation(), B->GetActorLocation()) < 600) { Best = B; BestDot = Dot; }
	}
	return Best;
}

bool AFarmGameMode::SwitchTo(AFarmPlayer* P, EAnimal Kind)
{
	if (P->GetKind() == Kind) return false;
	if (Story->HasTower()) { Toast(TEXT("먼저 탑에서 내려와야 해요")); return false; }
	const TObjectPtr<AFarmBuddy>* Found_ = Buddies.FindByPredicate([Kind](const AFarmBuddy* B) { return B->Kind == Kind && B->bJoined; });
	if (!Found_) { Toast(TEXT("아직 만나지 못한 친구예요")); return false; }
	AFarmBuddy* B = *Found_;
	const EAnimal OldKind = P->GetKind();
	const FVector OldFeet = P->GetFeet();
	const FRotator OldFacing = P->GetActorRotation(), NewFacing = B->GetActorRotation();
	if (!P->Become(Kind, B->GetActorLocation() - FVector(0, 0, GetAnimalSpec(Kind).HalfHeight)))
	{
		Toast(TEXT("그 친구가 좁은 곳에 있어요. 조금 움직인 뒤 다시 해 보세요"));
		return false;
	}
	P->SetActorRotation(NewFacing);
	B->Init(OldKind, OldFeet);
	B->SetActorRotation(OldFacing);
	Trail = { P->GetFeet() };
	return true;
}

void AFarmGameMode::LeadBand(AFarmPlayer* P, float DeltaTime)
{
	constexpr float Spacing = 25.f, Gap = 150.f;
	const FVector Here = P->GetFeet();
	if (Story->HasTower() || Story->InConcert()) { Trail = { Here }; return; }
	if (Trail.IsEmpty() || FVector::Dist2D(Trail.Last(), Here) > Spacing) Trail.Add(Here);
	if (Trail.Num() > 80) Trail.RemoveAt(0);

	int32 Place = 0;
	TArray<AFarmBuddy*> Line;
	for (AFarmBuddy* B : Buddies) if (B->bJoined) Line.Add(B);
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
		B->FollowTo(Spot, DeltaTime);
	}
}

void AFarmGameMode::UseAbility(AFarmPlayer* P)
{
	const FVector L = P->GetActorLocation();
	if (Story->LocksInput() || Story->HasTower()) { Story->Interact(P); return; }
	if (AFarmBuddy* B = BuddyToMeet(P))
	{
		B->Join();
		Story->Recruited(B->Kind);
		return;
	}
	if (Story->Interact(P)) return;
	if (AFarmTreasure* T = AbilityTarget(P))
	{
		if (T->Hide == EHide::Tree) P->LaunchCharacter(FVector(0, 0, 700), true, true);
		Sound(T->Hide == EHide::Buried ? EFarmSound::Dig : EFarmSound::Kick);
		T->Reveal();
		return;
	}
	if (AFarmBuddy* B = BuddyInView(P)) { SwitchTo(P, B->Kind); return; }

	switch (P->GetKind())
	{
	case EAnimal::Donkey: Toast(TEXT("히힝! 근처에 부술 상자가 없어요")); break;
	case EAnimal::Cat: Toast(TEXT("야옹. 타고 오를 만한 나무가 없어요")); break;
	case EAnimal::Dog:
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
		Sound(EFarmSound::Crow);
		Toast(TEXT("꼬끼오! 근처 동물들이 모여들어요"));
		break;
	default: break;
	}
}

FString AFarmGameMode::Hint() const
{
	const AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P) return FString();
	if (Story->LocksInput() || Story->HasTower()) return Story->Hint(P);
	if (const AFarmBuddy* B = BuddyToMeet(P)) return FString::Printf(TEXT("E: %s에게 말 걸기"), *GetAnimalSpec(B->Kind).Label);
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
			return FString::Printf(TEXT("%s   |   %s\nWASD 이동   Space 점프   Shift 달리기   E 상호작용   1~4 친구 바꾸기"), *S.Label, *S.Ability);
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

void AFarmGameMode::TickSelfTest(float DeltaTime)
{
	AFarmPlayer* P = Cast<AFarmPlayer>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P) return;
	StepTime += DeltaTime;
	auto Next = [&] { ++Step; StepTime = 0; Mark = P->GetActorLocation(); };
	auto Shot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("SelfTest") / Name, true, false); };
	auto Put = [&](FVector At) { P->GetCharacterMovement()->StopMovementImmediately(); P->SetActorLocation(At); };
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
		if (bFirst) Put((*B)->GetActorLocation() * FVector(1, 1, 0) + FVector(-220, 0, 75));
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
	case 2: // They line up behind the player
		Walk(FVector(5000, 0, 0));
		if (StepTime < 9) break;
		for (AFarmBuddy* B : Buddies)
		{
			const float D = FVector::Dist2D(B->GetActorLocation(), P->GetActorLocation());
			Check(D > 60 && D < 800 && B->GetActorLocation().Z < 120, FString::Printf(TEXT("%s follows, %.0f cm behind"), *GetAnimalSpec(B->Kind).Key, D));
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
			P->GetController()->SetControlRotation((B->GetActorLocation() - P->GetActorLocation()).Rotation());
		}
		Next();
		break;
	case 4: // Look at a friend and press E
	{
		if (StepTime < 1) break;
		const AFarmBuddy* B = BuddyInView(P);
		const EAnimal Want = B ? B->Kind : P->GetKind();
		P->UseAbility();
		Check(B && P->GetKind() == Want, TEXT("looking at a friend and pressing E takes control"));
		P->Become(EAnimal::Dog, FVector(0, -600, 0));
		P->GetController()->SetControlRotation(FRotator(-18, -90, 0));
		for (AFarmBuddy* X : Buddies) X->Init(X->Kind, FVector(0, 600, 0)); // Out of view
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
				const FVector Feet = T->GetActorLocation() + FVector(-200, 0, 0);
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
		if (AFarmTreasure* T = Nearest(FVector(1500, -3000, 0), Any))
		{
			if (bFirst) { Mark.X = Found; P->Become(Step == 9 ? EAnimal::Donkey : EAnimal::Cat, T->GetActorLocation() * FVector(1, 1, 0) + FVector(-420, 0, 0)); }
			else if (StepTime > .4f) { Walk(T->GetActorLocation()); P->JumpOrFlap(); }
			if (StepTime > 3) { Check(Found == int32(Mark.X), GetAnimalSpec(P->GetKind()).Key + TEXT(" cannot reach high treasure")); Next(); }
		}
		break;
	case 11: // Fly to every high treasure with real flaps
		if (AFarmTreasure* T = Nearest(P->GetActorLocation(), Any))
		{
			const FVector Goal = T->GetActorLocation();
			if (bFirst) { Mark.X = Treasures.Num(); P->Become(EAnimal::Rooster, Goal * FVector(1, 1, 0) + FVector(-480, 0, 0)); }
			else if (StepTime > .6f)
			{
				if (P->GetVelocity().Z < 40 && P->GetActorLocation().Z < Goal.Z + 90) P->JumpOrFlap();
				if (P->GetActorLocation().Z > Goal.Z + 25) Walk(Goal);
			}
			if (Treasures.Num() < Mark.X) StepTime = 0;
			if (StepTime > 14) { Check(false, TEXT("fly to ") + T->Label); Treasures.Remove(T); T->Destroy(); StepTime = 0; }
		}
		else { Check(Found == Total && Total == 15, FString::Printf(TEXT("all treasure found (%d/%d)"), Found, Total)); Next(); }
		break;
	case 12: if (StepTime > .5f) { Shot(TEXT("4_all.png")); Next(); } break;
	case 13: if (StepTime > 1.f) { FinishTest(); Next(); } break;
	default: break;
	}
}
