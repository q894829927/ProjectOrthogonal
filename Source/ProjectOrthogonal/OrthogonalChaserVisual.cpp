#include "OrthogonalChaserVisual.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UStaticMeshComponent* FOrthogonalChaserVisual::Build(AActor& Actor, USceneComponent* VisualRoot)
{
	VisualRoot->SetRelativeLocation(FVector(0, 0, 51));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Armor(TEXT("/Game/Prototype/Materials/M_Edge"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Steel(TEXT("/Game/Prototype/Materials/M_Steel"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Red(TEXT("/Game/Prototype/Materials/M_ChaserRed"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Light(TEXT("/Game/Prototype/Materials/M_Core"));

	auto AddPart = [&](const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material,
		const FVector& Location, const FRotator& Rotation, const FVector& Size)
	{
		auto* Part = Actor.CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
		Part->SetupAttachment(VisualRoot);
		Part->SetStaticMesh(Mesh);
		Part->SetMaterial(0, Material);
		Part->SetRelativeLocationAndRotation(Location, Rotation);
		Part->SetRelativeScale3D(Size / 100.);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(Material == Armor.Object);
		return Part;
	};

	AddPart(TEXT("Hull"), Sphere.Object, Armor.Object, FVector(0, 0, -5), FRotator::ZeroRotator, FVector(84, 82, 60));
	AddPart(TEXT("Seam"), Cylinder.Object, Red.Object, FVector(0, 0, -5), FRotator::ZeroRotator, FVector(85, 83, 5));

	// Keep the eye visible from every heading, with a slight cant towards local +X.
	const FRotator Tilt(-12, 0, 0);
	const FVector Axis = Tilt.RotateVector(FVector::UpVector);
	AddPart(TEXT("Rim"), Cylinder.Object, Steel.Object, Axis * 18, Tilt, FVector(56, 56, 8));
	AddPart(TEXT("Socket"), Cylinder.Object, Armor.Object, Axis * 24, Tilt, FVector(48, 48, 6));
	auto* Lens = AddPart(TEXT("Lens"), Sphere.Object, Red.Object, Axis * 27, Tilt, FVector(36, 38, 21));
	AddPart(TEXT("Pupil"), Sphere.Object, Light.Object, Axis * 37, Tilt, FVector(15, 7, 6));

	for (const int32 Side : {-1, 1})
	{
		const FRotator Sweep(12, -20 * Side, -10 * Side);
		const FVector Anchor(-3, Side * 35, -4);
		auto AddPanel = [&](const TCHAR* Name, UMaterialInterface* Material, const FVector& Offset, const FVector& Size)
		{
			AddPart(Name, Cube.Object, Material, Anchor + Sweep.RotateVector(Offset), Sweep, Size);
		};
		AddPanel(Side < 0 ? TEXT("LeftShell") : TEXT("RightShell"), Armor.Object, FVector::ZeroVector, FVector(46, 16, 24));
		AddPanel(Side < 0 ? TEXT("LeftFin") : TEXT("RightFin"), Steel.Object, FVector(7, 0, 15), FVector(32, 15, 6));
		AddPanel(Side < 0 ? TEXT("LeftVent") : TEXT("RightVent"), Red.Object, FVector(-13, 0, 15), FVector(7, 14, 7));
	}
	return Lens;
}

UStaticMeshComponent* FOrthogonalChaserVisual::BuildRanger(AActor& Actor, USceneComponent* VisualRoot)
{
	VisualRoot->SetRelativeLocation(FVector(0, 0, 51));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Armor(TEXT("/Game/Prototype/Materials/M_Edge"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Steel(TEXT("/Game/Prototype/Materials/M_Steel"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Gold(TEXT("/Game/Prototype/Materials/M_RangerGold"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Red(TEXT("/Game/Prototype/Materials/M_ChaserRed"));

	auto AddBlock = [&](const TCHAR* Name, UMaterialInterface* Material, const FVector& Center,
		const FRotator& Rotation, const FVector& Size)
	{
		auto* Part = Actor.CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
		Part->SetupAttachment(VisualRoot);
		Part->SetStaticMesh(Cube.Object);
		Part->SetMaterial(0, Material);
		Part->SetRelativeLocationAndRotation(Center, Rotation);
		Part->SetRelativeScale3D(Size / 100.);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(Material == Armor.Object);
		return Part;
	};

	const FRotator Diamond(0, 45, 0);
	AddBlock(TEXT("RangerHull"), Armor.Object, FVector(0, 0, -7), Diamond, FVector(52, 52, 32));
	AddBlock(TEXT("RangerCollar"), Steel.Object, FVector(0, 0, 11), Diamond, FVector(41, 41, 6));
	AddBlock(TEXT("RangerSocket"), Armor.Object, FVector(0, 0, 15), Diamond, FVector(35, 35, 6));
	AddBlock(TEXT("RangerNose"), Red.Object, FVector(31, 0, 3), Diamond, FVector(16, 16, 15));
	auto* Crystal = AddBlock(TEXT("RangerCrystal"), Gold.Object, FVector(0, 0, 24),
		FRotator(0, 45, 32), FVector(23, 23, 23));

	// Swept wings point away from local +X, leaving the leading red tip visible while aiming.
	for (const int32 Side : {-1, 1})
	{
		const FRotator Sweep(0, 35 * Side, -12 * Side);
		const FVector Center(-5, 33 * Side, 1);
		AddBlock(Side < 0 ? TEXT("LeftWing") : TEXT("RightWing"), Armor.Object,
			Center, Sweep, FVector(18, 42, 16));
		AddBlock(Side < 0 ? TEXT("LeftInlay") : TEXT("RightInlay"), Gold.Object,
			Center + Sweep.RotateVector(FVector(1, 0, 10)), Sweep, FVector(11, 37, 6));
		AddBlock(Side < 0 ? TEXT("LeftTip") : TEXT("RightTip"), Red.Object,
			Center + Sweep.RotateVector(FVector(0, 19 * Side, 1)), Sweep, FVector(19, 5, 17));
	}
	return Crystal;
}
