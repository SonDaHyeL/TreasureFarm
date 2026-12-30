#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FarmPreview.generated.h"

/** Developer camera: -FarmCams=file takes one picture per line (name x y z pitch yaw) into Saved/Shots, then quits. */
UCLASS()
class AFarmPreview : public AActor
{
	GENERATED_BODY()
public:
	AFarmPreview();
	static void Start(UWorld* World);
	virtual void Tick(float DeltaTime) override;

private:
	struct FView { FString Name; FVector At; FRotator Look; };
	TArray<FView> Views;
	UPROPERTY() TObjectPtr<class ACameraActor> Camera;
	int32 Current = -1;
	float Wait = 6.f;
	bool bShot = false;
};
