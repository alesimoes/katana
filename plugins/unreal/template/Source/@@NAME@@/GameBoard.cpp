#include "GameBoard.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

// The field lies on the ground, centered on the actor: rules X is world Y, rules Y is world -X.
static FVector ToWorld(float X, float Y, float Z)
{
	return FVector(Rules::Height / 2 - Y, X - Rules::Width / 2, Z);
}

AGameBoard::AGameBoard()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Player = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Player"));
	Player->SetupAttachment(RootComponent);
	Player->SetStaticMesh(Sphere.Object);
	Player->SetRelativeScale3D(FVector(Rules::PlayerRadius / 50));      // the engine's sphere has a radius of 50

	Spark = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Spark"));
	Spark->SetupAttachment(RootComponent);
	Spark->SetStaticMesh(Sphere.Object);
	Spark->SetRelativeScale3D(FVector(Rules::SparkRadius / 50));

	Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
	Lamp->SetupAttachment(Player);
	Lamp->SetRelativeLocation(FVector(0, 0, 200));
}

void AGameBoard::BeginPlay()
{
	Super::BeginPlay();
	Game = Rules::Game(FMath::Rand());
}

void AGameBoard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	float DX = 0, DY = 0;
	if (const APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0))
	{
		DX = (Controller->IsInputKeyDown(EKeys::Right) ? 1 : 0) - (Controller->IsInputKeyDown(EKeys::Left) ? 1 : 0);
		DY = (Controller->IsInputKeyDown(EKeys::Down) ? 1 : 0) - (Controller->IsInputKeyDown(EKeys::Up) ? 1 : 0);
		if (Game.Over && Controller->IsInputKeyDown(EKeys::Enter)) Game = Rules::Game(FMath::Rand());
	}
	Pending = FMath::Min(0.25f, Pending + DeltaSeconds);
	for (; Pending >= Rules::Step; Pending -= Rules::Step) Game.Advance(DX, DY);

	Player->SetRelativeLocation(ToWorld(Game.X, Game.Y, Rules::PlayerRadius));
	Spark->SetRelativeLocation(ToWorld(Game.SparkX, Game.SparkY, Rules::SparkRadius));
	Lamp->SetIntensity(5000 * Game.Light);
}
