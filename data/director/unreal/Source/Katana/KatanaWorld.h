// O jogo dentro do motor. As regras (andar, lutar, atirar, missoes) estao em Rules/, em C++ puro, testadas sem o motor; aqui elas so ganham imagem:
// modelos, animacoes, camera, luz, teclado e textos. Regras so deste jogo: KatanaExtra.cpp, que gerar de novo nao apaga.
#pragma once
#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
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

// O corpo de uma pessoa: depois da animacao, a capa, a saia e o cabelo comprido balancam (Rules/KSway.h) antes de a pose ir para a tela.
UCLASS()
class KATANA_API UKatanaBody : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	virtual void FinalizeBoneTransform() override;
	bool SetupSway(const FString& Rules, const FString& Motion);      // o texto de data/rules.json e o de data/motion/<pessoa>.json, que traz a roupa em que a tranca bate. false = o modelo nao tem ossos de pano
	void Wake(bool bOn, const FVector& Wind, double Floor);      // chamado a cada quadro; bOn falso = longe da camera, fica a animacao

private:
	struct FSwayState;
	TSharedPtr<FSwayState> Sway;
};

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
	UKatanaBody* NewSkeletal(class USkeletalMesh* Mesh);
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
