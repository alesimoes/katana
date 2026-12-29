// O jogo dentro do motor. As regras (andar, lutar, atirar, missoes) estao em Rules/, em C++ puro, testadas sem o motor; aqui elas so ganham imagem:
// modelos, animacoes, camera, luz, teclado e textos. Regras so deste jogo: KatanaExtra.cpp, que gerar de novo nao apaga.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "KatanaWorld.generated.h"

class UCameraComponent;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMeshComponent;
class USceneComponent;
class USkyLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
struct FKatanaPlay;

UCLASS()
class KATANA_API AKatanaWorld : public AActor
{
	GENERATED_BODY()

public:
	AKatanaWorld();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	TSharedPtr<FKatanaPlay> Play;      // a partida e o que esta na tela: KatanaWorld.cpp

	UStaticMeshComponent* NewStatic(UStaticMesh* Mesh);
	class USkeletalMeshComponent* NewSkeletal(class USkeletalMesh* Mesh);
	UObject* Load(const FString& Path);

	UPROPERTY() TObjectPtr<USceneComponent> Base;
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY() TMap<FString, TObjectPtr<UObject>> Loaded;      // seguro contra a coleta de lixo
};

UCLASS()
class KATANA_API AKatanaHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
	UPROPERTY() TObjectPtr<AKatanaWorld> World;
};

UCLASS()
class KATANA_API AKatanaGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKatanaGameMode();
	virtual void StartPlay() override;
};
