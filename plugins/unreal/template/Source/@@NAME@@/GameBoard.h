#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules.h"
#include "GameBoard.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

// Joins input, rules and drawing: it advances the rules in fixed steps and moves two meshes.
UCLASS()
class @@NAME_API@@ AGameBoard : public AActor
{
	GENERATED_BODY()

public:
	AGameBoard();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Player;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Spark;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Lamp;

	Rules::Game Game{1};
	float Pending = 0.0f;
};
