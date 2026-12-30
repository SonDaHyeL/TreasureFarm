#include "FarmPerson.h"
#include "FarmAnimals.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	USkeletalMesh* LoadPart(const TCHAR* Name)
	{
		return LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/FabImports/People/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	const FRotator Facing(0, -90, 0); // The pack looks along Y
	constexpr float Tall = 180;
}

void UFarmPerson::Dress(TArrayView<const FFarmWear> Clothes)
{
	Main = NewObject<UPoseableMeshComponent>(GetOwner());
	Main->SetupAttachment(this);
	Main->SetRelativeRotation(Facing);
	if (USkeletalMesh* Mesh = LoadPart(TEXT("Body_010")))
	{
		Main->SetSkinnedAssetAndUpdate(Mesh);
		Main->SetRelativeScale3D(FVector(Tall / FMath::Max(.01, Mesh->GetBounds().BoxExtent.Z * 2))); // The pack is made in metres
	}
	Main->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Main->RegisterComponent();
	for (const FFarmWear& Item : Clothes) Wear(Item);
	const int32 First = Parts.Num();
	for (const TCHAR* Face : { TEXT("Male_emotion_usual_001"), TEXT("Male_emotion_happy_002"), TEXT("Male_emotion_angry_003") }) Wear({ Face });
	for (int32 i = First; i < Parts.Num(); ++i) Faces.Add(Parts[i]);
	Look(EFace::Usual);
	Pose(FPose());
}

void UFarmPerson::Look(EFace Face)
{
	for (int32 i = 0; i < Faces.Num(); ++i) Faces[i]->SetVisibility(i == int32(Face));
}

UFarmPerson::FPose UFarmPerson::Walk(float Stride, float Swing)
{
	FPose P;
	const float S = FMath::Sin(Stride) * Swing, C = FMath::Cos(Stride) * Swing;
	P.LegL = S; P.LegR = -S;
	P.KneeL = Swing * .15f + FMath::Max(0.f, C) * 1.2f;
	P.KneeR = Swing * .15f + FMath::Max(0.f, -C) * 1.2f;
	P.ArmL = -S; P.ArmR = S;
	P.ElbowL = P.ElbowR = 12 + Swing * 1.2f;
	P.Lean = Swing * .2f;
	return P;
}

void UFarmPerson::Wear(const FFarmWear& Item)
{
	USkeletalMesh* Mesh = LoadPart(Item.Part);
	if (!Mesh || !Main) return;
	USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(GetOwner());
	C->SetupAttachment(Main);
	C->SetSkeletalMeshAsset(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->RegisterComponent();
	C->SetLeaderPoseComponent(Main);
	if (Item.Tint != FLinearColor::White)
		for (int32 i = 0; i < C->GetNumMaterials(); ++i)
			if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(i)) M->SetVectorParameterValue(TEXT("Tint"), Item.Tint);
	Parts.Add(C);
}

UStaticMeshComponent* UFarmPerson::OnHead(const TCHAR* Shape, FVector At, FVector Size, FLinearColor Color, FRotator Turn)
{
	if (!Main || !Main->GetSkinnedAsset()) return nullptr;
	UStaticMeshComponent* C = AddShape(GetOwner(), Main, Shape, At, Size, Color, Turn);
	const FTransform InMesh = FTransform(Turn, At, C->GetRelativeScale3D()) * Main->GetRelativeTransform().Inverse();
	C->AttachToComponent(Main, FAttachmentTransformRules::KeepRelativeTransform, TEXT("Head"));
	C->SetRelativeTransform(InMesh.GetRelativeTransform(Rest(TEXT("Head"))));
	return C;
}

FTransform UFarmPerson::Rest(FName Bone) const
{
	const FReferenceSkeleton& Bones = Main->GetSkinnedAsset()->GetRefSkeleton();
	FTransform Out;
	for (int32 i = Bones.FindBoneIndex(Bone); i != INDEX_NONE; i = Bones.GetParentIndex(i)) Out = Out * Bones.GetRefBonePose()[i];
	return Out;
}

void UFarmPerson::Point(FName Bone, FName Child, const FVector& Way)
{
	const FTransform From = Rest(Bone);
	const FVector Was = (Rest(Child).GetLocation() - From.GetLocation()).GetSafeNormal(), Is = Facing.UnrotateVector(Way).GetSafeNormal();
	Main->SetBoneRotationByName(Bone, (FQuat::FindBetweenNormals(Was, Is) * From.GetRotation()).Rotator(), EBoneSpaces::ComponentSpace);
}

void UFarmPerson::Pose(const FPose& P)
{
	if (!Main || !Main->GetSkinnedAsset()) return;
	auto Way = [](float Angle, float Out) { const float A = FMath::DegreesToRadians(Angle); return FVector(FMath::Sin(A), Out, -FMath::Cos(A)); };
	const float Lean = FMath::DegreesToRadians(P.Lean);
	Point(TEXT("Spine"), TEXT("Spine1"), FVector(FMath::Sin(Lean), 0, FMath::Cos(Lean)));
	Point(TEXT("LeftUpLeg"), TEXT("LeftLeg"), Way(P.LegL, -.06f));
	Point(TEXT("LeftLeg"), TEXT("LeftFoot"), Way(P.LegL - P.KneeL, -.03f));
	Point(TEXT("RightUpLeg"), TEXT("RightLeg"), Way(P.LegR, .06f));
	Point(TEXT("RightLeg"), TEXT("RightFoot"), Way(P.LegR - P.KneeR, .03f));
	Point(TEXT("LeftArm"), TEXT("LeftForeArm"), Way(P.ArmL, -P.Spread));
	Point(TEXT("LeftForeArm"), TEXT("LeftHand"), Way(P.ArmL + P.ElbowL, -P.Spread * .4f));
	Point(TEXT("RightArm"), TEXT("RightForeArm"), Way(P.ArmR, P.Spread));
	Point(TEXT("RightForeArm"), TEXT("RightHand"), Way(P.ArmR + P.ElbowR, P.Spread * .4f));
}
