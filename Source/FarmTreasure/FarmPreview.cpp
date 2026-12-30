#include "FarmPreview.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

AFarmPreview::AFarmPreview()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AFarmPreview::Start(UWorld* World)
{
	FString File;
	if (!FParse::Value(FCommandLine::Get(), TEXT("FarmCams="), File)) return;
	AFarmPreview* P = World->SpawnActor<AFarmPreview>();
	TArray<FString> Lines, W;
	FFileHelper::LoadFileToStringArray(Lines, *File);
	for (const FString& L : Lines)
	{
		if (L.ParseIntoArrayWS(W) < 6) continue;
		P->Views.Add({ W[0], FVector(FCString::Atof(*W[1]), FCString::Atof(*W[2]), FCString::Atof(*W[3])), FRotator(FCString::Atof(*W[4]), FCString::Atof(*W[5]), 0) });
	}
	P->Camera = World->SpawnActor<ACameraActor>();
	P->Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	P->Camera->GetCameraComponent()->SetFieldOfView(75);
}

void AFarmPreview::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetViewTarget(Camera);
	Wait -= DeltaTime;
	if (Wait > 0) return;
	if (Current >= 0 && !bShot)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / Views[Current].Name + TEXT(".png"), false, false);
		bShot = true;
		Wait = .5f;
		return;
	}
	if (++Current >= Views.Num()) { FPlatformMisc::RequestExit(false); Wait = 1000; return; }
	Camera->SetActorLocationAndRotation(Views[Current].At, Views[Current].Look);
	bShot = false;
	Wait = 1.5f;
}
