#include "KatanaWorld.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "KatanaExtra.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rules/KFar.h"
#include "Rules/KSway.h"

// ---- dos eixos do jogo (metros, Y para cima, frente -Z) para os do motor (centimetros, Z para cima): a importacao de glTF troca Y com Z ----
static FVector Where(const kg::V3& P) { return FVector(P.x, P.z, P.y) * 100.0; }
static FQuat Facing(double Yaw, double Pitch = 0, double Roll = 0)      // giro em torno de Y, depois X e Z do proprio corpo
{
	const FQuat A(FVector(0, 0, 1), -Yaw), B(FVector(1, 0, 0), -Pitch), C(FVector(0, 1, 0), -Roll);
	return A * B * C;
}
static FTransform Held(const std::vector<double>& P)      // posicao e quaternio de uma arma no osso
{
	if (P.size() < 7) return FTransform::Identity;
	return FTransform(FQuat(-P[3], -P[5], -P[4], P[6]).GetNormalized(), FVector(P[0], P[2], P[1]) * 100.0);
}
static FString Text(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
static std::string ReadData(const FString& Path)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) return std::string();
	return std::string(reinterpret_cast<const char*>(Bytes.GetData()), static_cast<size_t>(Bytes.Num()));
}

// ---- pano e cabelo: a mesma troca de eixos, nos dois sentidos ----
static kg::Bone ToGame(const FTransform& T) { const FVector P = T.GetLocation() / 100.0; const FQuat Q = T.GetRotation(); kg::Bone B; B.p = kg::V3(P.X, P.Z, P.Y); B.q = {-Q.X, -Q.Z, -Q.Y, Q.W}; return B; }
struct UKatanaBody::FSwayState { kg::Sway Rules; std::vector<kg::Bone> Rest; std::vector<int> Moved; bool bOn = false; kg::V3 Wind; double Floor = 0; double Last = -1; };

bool UKatanaBody::SetupSway(const FString& Rules, const FString& Motion)
{
	Sway.Reset();
	const USkeletalMesh* M = GetSkeletalMeshAsset();
	if (!M) return false;
	const FReferenceSkeleton& R = M->GetRefSkeleton();
	TSharedPtr<FSwayState> S = MakeShared<FSwayState>();
	TArray<FTransform> Whole;
	for (int32 I = 0; I < R.GetNum(); I++)
	{
		const int32 Up = R.GetParentIndex(I);
		Whole.Add(Up >= 0 ? R.GetRefBonePose()[I] * Whole[Up] : R.GetRefBonePose()[I]);
		kg::Bone B = ToGame(Whole[I]);
		B.name = TCHAR_TO_UTF8(*R.GetBoneName(I).ToString());
		B.up = Up;
		S->Rest.push_back(B);
	}
	if (!S->Rules.setup(S->Rest, kg::Json::parse(TCHAR_TO_UTF8(*Rules))["sway"], kg::Json::parse(TCHAR_TO_UTF8(*Motion))["life"]["sway"])) return false;
	for (const auto& N : S->Rules.nets) S->Moved.insert(S->Moved.end(), N.bones.begin(), N.bones.end());
	Sway = S;
	return true;
}

void UKatanaBody::Wake(bool bOn, const FVector& Wind, double Floor)
{
	if (!Sway) return;
	if (!bOn) Sway->Rules.forget();
	Sway->bOn = bOn; Sway->Floor = Floor; Sway->Wind = kg::V3(Wind.X, Wind.Z, Wind.Y);
}

void UKatanaBody::FinalizeBoneTransform()
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0;
	TArray<FTransform>& T = GetEditableComponentSpaceTransforms();
	if (Sway && Sway->bOn && T.Num() == static_cast<int32>(Sway->Rest.size()))
	{
		std::vector<kg::Bone> Pose;
		for (const FTransform& X : T) Pose.push_back(ToGame(X));
		const kg::Bone At = ToGame(GetComponentTransform());
		if (Sway->Last >= 0) Sway->Rules.step(Now - Sway->Last, Pose, At.p, At.q, Sway->Wind, Sway->Floor);
		Sway->Last = Now;
		for (const int I : Sway->Moved)
		{
			const kg::Bone& B = Pose[static_cast<size_t>(I)];
			T[I].SetLocation(FVector(B.p.x, B.p.z, B.p.y) * 100.0);
			T[I].SetRotation(FQuat(-B.q.x, -B.q.z, -B.q.y, B.q.w).GetNormalized());
		}
	}
	Super::FinalizeBoneTransform();      // daqui a pose segue para o desenho
}

struct FKatanaPerson
{
	UKatanaBody* Body = nullptr;
	UStaticMeshComponent* Plain = nullptr;      // forma lisa no lugar do modelo que ainda nao foi feito
	std::string Clip;
	int Serial = -1;
	std::map<std::string, std::pair<UStaticMeshComponent*, UStaticMeshComponent*>> Arms;      // arma e a flecha dela
	std::map<std::string, UKatanaBody*> Gear;      // moto, bola, corda...: tem as mesmas animacoes da pessoa
	std::string Moving;
	std::vector<USkeletalMeshComponent*> Copies;      // as malhas de longe: seguem a pose de Body, cada uma aparece na distancia dela
	kg::Far Far;
};

struct FKatanaPlay : kg::Screen
{
	AKatanaWorld* World = nullptr;
	kg::Game Game;
	kg::Json Assets;      // assets.json, que Content/Python/katana_import.py grava: onde cada modelo e cada movimento ficou no projeto
	std::map<const kg::Mover*, FKatanaPerson> People;
	std::map<std::string, UStaticMeshComponent*> Cars;
	std::vector<UStaticMeshComponent*> Scene, Items;
	std::map<const kg::Shot*, UStaticMeshComponent*> Shots;
	std::vector<std::string> Choices;
	std::string Who, Line, Ask, Note, CardTitle, CardText;
	double NoteTime = 0, CardTime = 0, Rest = 0;
	bool Menu = true, HasSave = false;
	kg::Json Sway;      // rules.json, "sway"
	kg::Json FarRules;      // rules.json, "far"
	std::map<std::string, std::pair<std::vector<UStaticMesh*>, kg::Far>> Levels;      // de um carro ou objeto: o modelo inteiro e as copias de longe
	std::string Weather = "clear";
	int Swaying = 0;      // quantas pessoas balancam neste quadro

	FString SaveFile() const { return FPaths::ProjectSavedDir() / TEXT("katana_story.json"); }
	virtual void place(const std::string&) override;
	virtual void sky(double Hour, const std::string& Weather) override;
	virtual void note(const std::string& T) override { Note = T; NoteTime = 4; }
	virtual void card(const std::string& Title, const std::string& T) override { CardTitle = Title; CardText = T; CardTime = 3.5; }
	virtual void line(const std::string& Name, const std::string& T) override { Who = Name; Line = T; }
	virtual void options(const std::string& A, const std::vector<std::string>& O) override { Ask = A; Choices = O; }
	virtual void closeTalk() override { Who.clear(); Line.clear(); Ask.clear(); Choices.clear(); }
	virtual void save() override { FFileHelper::SaveStringToFile(Text(Game.saved()), *SaveFile(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM); }
	virtual void told(const char* What, const std::string& Value) override { KatanaExtra::Told(Game, What, Value); }

	UStaticMesh* Mesh(const std::string& Id) { return Cast<UStaticMesh>(World->Load(Text(Assets[Id]["mesh"].s))); }
	UStaticMesh* Shape(const TCHAR* Name) { return Cast<UStaticMesh>(World->Load(FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name))); }
	double Away(const FVector& P) const { return FVector::Dist(World->Camera->GetComponentLocation(), P) / 100.0; }
	UStaticMesh* MeshAt(const std::string& Id, const std::string& Who, const FVector& P)      // a malha de Id para a distancia em que Who esta
	{
		auto I = Levels.find(Who);
		if (I == Levels.end())
		{
			I = Levels.emplace(Who, std::make_pair(std::vector<UStaticMesh*>{Mesh(Id)}, kg::Far())).first;
			std::vector<UStaticMesh*>& L = I->second.first;
			while (L[0] && Assets[Id + "_lod" + std::to_string(L.size())]["mesh"].s.size()) { UStaticMesh* C = Mesh(Id + "_lod" + std::to_string(L.size())); if (!C) break; L.push_back(C); }
			if (L[0]) I->second.second.setup(FarRules, L[0]->GetBounds().BoxExtent.GetMax() / 50.0, L.size() - 1);
		}
		return I->second.first[static_cast<size_t>(I->second.second.look(Away(P)))];
	}
	static void Drop(UActorComponent* C) { if (C) C->DestroyComponent(); }
	void Forget(FKatanaPerson& P);
	void Dress(const kg::Mover& M, FKatanaPerson& P);
	void Show(const kg::Mover& M, FKatanaPerson& P);
	void Arm(const kg::Life& L, FKatanaPerson& P);
	void Update();
	void Keys(APlayerController& C, double Seconds);
};

void FKatanaPlay::Forget(FKatanaPerson& P)
{
	for (auto& A : P.Arms) { Drop(A.second.first); Drop(A.second.second); }
	for (auto& G : P.Gear) Drop(G.second);
	for (USkeletalMeshComponent* C : P.Copies) Drop(C);
	Drop(P.Body);
	Drop(P.Plain);
}

void FKatanaPlay::place(const std::string& Id)
{
	for (UStaticMeshComponent* C : Scene) Drop(C);
	for (UStaticMeshComponent* C : Items) Drop(C);
	for (auto& C : Cars) Drop(C.second);
	for (auto& S : Shots) Drop(S.second);
	for (auto& P : People) Forget(P.second);
	Scene.clear(); Items.clear(); Cars.clear(); Shots.clear(); People.clear();
	if (UStaticMesh* M = Mesh(Id)) { Scene.push_back(World->NewStatic(M)); return; }
	UStaticMeshComponent* Floor = World->NewStatic(Shape(TEXT("Plane")));
	Floor->SetWorldScale3D(FVector(400, 400, 1));
	Scene.push_back(Floor);
}

void FKatanaPlay::sky(double Hour, const std::string& Weather)
{
	this->Weather = Weather;
	const double Up = FMath::Sin((Hour - 6) / 12 * kg::KPi);
	const bool bNight = Up < 0, bDull = Weather != "clear";
	const double Height = FMath::RadiansToDegrees(FMath::Max(FMath::Abs(Up), 0.12) * 1.25);
	World->Sun->SetWorldRotation(FRotator(-Height, -60 + (Hour - 12) * 12, 0));
	World->Sun->SetIntensity((bNight ? 0.4 : FMath::Lerp(3.0, 9.0, FMath::Clamp(Up, 0.0, 1.0))) * (bDull ? 0.35 : 1.0));
	World->Sun->SetLightColor(bNight ? FLinearColor(0.62f, 0.72f, 1.f) : FLinearColor(1.f, 0.96f, 0.9f));
	World->Fog->SetFogDensity(Weather == "fog" ? 0.25f : Weather == "rain" ? 0.06f : 0.01f);
}

void FKatanaPlay::Dress(const kg::Mover& M, FKatanaPerson& P)
{
	const kg::Json& A = Assets[M.look];
	if (USkeletalMesh* S = Cast<USkeletalMesh>(World->Load(Text(A["skeletal"].s)))) { P.Body = World->NewSkeletal(S); P.Body->SetAnimationMode(EAnimationMode::AnimationSingleNode); P.Body->SetupSway(FString(UTF8_TO_TCHAR(ReadData(FPaths::ProjectContentDir() / TEXT("Katana/data/rules.json")).c_str())), FString(UTF8_TO_TCHAR(ReadData(FPaths::ProjectContentDir() / TEXT("Katana/data/motion") / Text(M.look + ".json")).c_str()))); }
	else { P.Plain = World->NewStatic(Shape(TEXT("Cylinder"))); P.Plain->SetWorldScale3D(FVector(0.56, 0.56, M.tall)); }
	if (P.Body)
	{
		for (int N = 1; Assets[M.look + "_lod" + std::to_string(N)]["skeletal"].s.size(); N++)
		{
			USkeletalMesh* S = Cast<USkeletalMesh>(World->Load(Text(Assets[M.look + "_lod" + std::to_string(N)]["skeletal"].s)));
			if (!S) break;
			USkeletalMeshComponent* C = World->NewSkeletal(S);
			C->SetLeaderPoseComponent(P.Body);
			C->SetVisibility(false);
			P.Copies.push_back(C);
		}
		if (!P.Copies.empty()) P.Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;      // escondido, continua a mover as copias
		P.Far.setup(FarRules, P.Body->GetSkeletalMeshAsset()->GetBounds().BoxExtent.GetMax() / 50.0, P.Copies.size());
	}
	if (!M.life || !P.Body) return;
	for (const auto& W : M.life->data->arms)
	{
		auto& C = P.Arms[W.first];
		if (UStaticMesh* B = Mesh("weapons/" + W.first)) C.first = World->NewStatic(B);
		if (UStaticMesh* B = W.second.ammo.empty() ? nullptr : Mesh("weapons/" + W.second.ammo)) C.second = World->NewStatic(B);
	}
	for (const std::string& N : M.life->data->gear)
	{
		USkeletalMesh* S = Cast<USkeletalMesh>(World->Load(Text(Assets["gear/" + M.look + "/" + N]["skeletal"].s)));
		if (!S) continue;
		UKatanaBody* G = P.Gear[N] = World->NewSkeletal(S);
		G->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		G->SetVisibility(false);
	}
}

void FKatanaPlay::Arm(const kg::Life& L, FKatanaPerson& P)
{
	for (auto& A : P.Arms)
	{
		const kg::Weapon& W = L.data->arms.at(A.first);
		UStaticMeshComponent* C = A.second.first;
		if (!C) continue;
		const bool bHeld = L.held && !L.reaching() && !L.put() && (L.held->name == A.first || L.held->with == A.first);
		const std::string& Bone = bHeld ? W.bone : W.holsterBone;
		const bool bOn = !Bone.empty() && L.arms.count(A.first) > 0;
		C->SetVisibility(bOn);
		const FTransform B = P.Body->GetSocketTransform(FName(*Text(Bone)));
		const FTransform At = Held(bHeld ? W.hand : W.holster) * FTransform(B.GetRotation(), B.GetLocation());      // a escala do osso nao vale para a arma
		if (bOn) C->SetWorldTransform(At);
		UStaticMeshComponent* Ammo = A.second.second;
		if (!Ammo) continue;
		const bool bAmmo = bOn && bHeld && L.shownAmmo && W.nock0.size() > 6 && W.nock1.size() > 6;
		Ammo->SetVisibility(bAmmo);
		if (!bAmmo) continue;
		FTransform N;
		N.Blend(Held(W.nock0), Held(W.nock1), static_cast<float>(L.drawn()));
		Ammo->SetWorldTransform(N * At);
	}
}

void FKatanaPlay::Show(const kg::Mover& M, FKatanaPerson& P)
{
	const bool bRiding = M.isPlayer && Game.player->car;
	if (P.Plain) { P.Plain->SetVisibility(!bRiding); P.Plain->SetWorldLocationAndRotation(Where(M.pos + kg::V3(0, M.down ? 0.28 : M.tall / 2, 0)), M.down ? Facing(M.yaw, kg::KPi / 2) : Facing(M.yaw)); return; }
	if (!P.Body) return;
	const int Level = P.Far.look(Away(Where(M.pos + kg::V3(0, M.tall / 2, 0))));
	P.Body->SetVisibility(!bRiding && Level == 0);
	P.Body->SetWorldLocationAndRotation(Where(M.pos), Facing(M.yaw + kg::KPi));
	for (size_t I = 0; I < P.Copies.size(); I++) { P.Copies[I]->SetVisibility(!bRiding && Level == static_cast<int>(I) + 1); P.Copies[I]->SetWorldLocationAndRotation(Where(M.pos), Facing(M.yaw + kg::KPi)); }
	kg::Pose Q;
	const double Speed = std::hypot(M.vel.x, M.vel.z);
	if (M.life) Q = M.life->pose();
	else { Q.clip = Speed < 0.2 ? "idle" : Speed > 3.2 ? "run" : "walk"; Q.speed = Speed < 0.2 ? 1 : kg::clampd(Speed / (Speed > 3.2 ? 4.5 : 1.4), 0.6, 1.6); }
	if (Q.clip != P.Clip || Q.serial != P.Serial)
	{
		if (UAnimSequence* S = Cast<UAnimSequence>(World->Load(Text(Assets[M.look]["clips"][Q.clip].s))))
		{
			const kg::Clip* C = M.life ? M.life->clip(Q.clip) : nullptr;
			P.Body->PlayAnimation(S, !C || C->loop);
		}
		P.Clip = Q.clip; P.Serial = Q.serial;
	}
	if (Q.at >= 0) { P.Body->SetPlayRate(0.f); P.Body->SetPosition(static_cast<float>(Q.at), false); }      // golpe: o instante e o das regras, para a mao estar onde o dano esta
	else P.Body->SetPlayRate(static_cast<float>(Q.speed));
	if (M.life) Arm(*M.life, P);
	for (auto& G : P.Gear)      // a coisa toca o mesmo movimento, no mesmo instante e no mesmo lugar
	{
		const kg::Clip* C = M.life->clip(P.Clip);
		const bool bOn = !bRiding && C && C->gear == G.first;
		G.second->SetVisibility(bOn);
		if (!bOn) continue;
		if (P.Moving != P.Clip) if (UAnimSequence* S = Cast<UAnimSequence>(World->Load(Text(Assets["gear/" + M.look + "/" + G.first]["clips"][P.Clip].s)))) { G.second->PlayAnimation(S, C->loop); G.second->SetPlayRate(0.f); }
		G.second->SetPosition(P.Body->GetPosition(), false);
		G.second->SetWorldLocationAndRotation(Where(M.pos), Facing(M.yaw + kg::KPi));
	}
	P.Moving = P.Clip;
	const kg::Json& Air = Sway["wind"][Weather];
	const bool bNear = Swaying < Sway["people"].num() && FVector::Dist(World->Camera->GetComponentLocation(), Where(M.pos)) < Sway["far"].num() * 100.0;
	if (bNear && !bRiding) Swaying++;
	P.Body->Wake(bNear && !bRiding, Where(kg::Sway::wind(World->GetWorld()->GetTimeSeconds(), Air.num(0.8))) / 100.0, M.onFloor ? M.pos.y : M.pos.y - 100.0);      // no ar nao ha chao debaixo dos pes para a barra bater
}

void FKatanaPlay::Update()
{
	std::vector<const kg::Mover*> Now{Game.player.get()};
	for (const kg::Npc* N : Game.npcs) Now.push_back(N);
	for (auto I = People.begin(); I != People.end();) if (std::find(Now.begin(), Now.end(), I->first) == Now.end()) { Forget(I->second); I = People.erase(I); } else ++I;
	Swaying = 0;
	for (const kg::Mover* M : Now) { const bool bNew = !People.count(M); FKatanaPerson& P = People[M]; if (bNew) Dress(*M, P); Show(*M, P); }
	for (const auto& C : Game.cars)
	{
		UStaticMeshComponent*& V = Cars[C.first];
		const kg::Car& K = *C.second;
		const kg::V3 Size = K.info.high - K.info.low;
		UStaticMesh* M = MeshAt(C.first, C.first, Where(K.pos));
		if (V && M && V->GetStaticMesh() != M) V->SetStaticMesh(M);
		if (!V) { V = World->NewStatic(M ? M : Shape(TEXT("Cube"))); if (!M) V->SetWorldScale3D(FVector(Size.x, Size.z, Size.y)); }
		V->SetWorldLocationAndRotation(Where(K.pos + kg::V3(0, M ? 0 : K.info.low.y + Size.y / 2, 0)), Facing(K.yaw, K.pitch, K.roll));
	}
	while (Items.size() > Game.loot.size()) { Drop(Items.back()); Items.pop_back(); }
	for (size_t I = 0; I < Game.loot.size(); I++)
	{
		UStaticMesh* M = MeshAt(Game.loot[I].item, "item " + std::to_string(I) + " " + Game.loot[I].item, Where(Game.loot[I].pos));
		UStaticMesh* Want = M ? M : Shape(TEXT("Sphere"));
		if (I >= Items.size()) Items.push_back(World->NewStatic(Want));
		else if (Items[I]->GetStaticMesh() != Want) Items[I]->SetStaticMesh(Want);
		Items[I]->SetWorldScale3D(FVector(M ? 1.0 : 0.24));
		Items[I]->SetWorldLocation(Where(Game.loot[I].pos + kg::V3(0, M ? 0 : 0.7, 0)));
	}
	for (auto I = Shots.begin(); I != Shots.end();) { bool bOn = false; for (const auto& S : Game.shots) bOn |= S.get() == I->first; if (bOn) ++I; else { Drop(I->second); I = Shots.erase(I); } }
	for (const auto& S : Game.shots)
	{
		UStaticMeshComponent*& V = Shots[S.get()];
		if (!V) { UStaticMesh* M = Mesh("weapons/" + S->model); V = World->NewStatic(M ? M : Shape(TEXT("Cylinder"))); if (!M) V->SetWorldScale3D(FVector(0.02, 0.02, 0.7)); }
		V->SetWorldLocationAndRotation(Where(S->pos), FQuat::FindBetweenNormals(FVector(0, 0, 1), Where(S->dir).GetSafeNormal()) * FQuat(FVector(1, 0, 0), -S->turn));      // a ponta do modelo e para cima
	}
	const FVector Eye = Where(Game.player->eye);
	World->Camera->SetWorldLocationAndRotation(Eye, (Where(Game.player->aimAt) - Eye).Rotation());
}

void FKatanaPlay::Keys(APlayerController& C, double Seconds)
{
	const auto Down = [&](const FKey& K) { return C.IsInputKeyDown(K); };
	const auto Hit = [&](const FKey& K) { return C.WasInputKeyJustPressed(K); };
	if (Hit(EKeys::Escape) || Hit(EKeys::P) || Hit(EKeys::Gamepad_Special_Right)) Menu = !Menu;
	static const FKey Digit[4] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four};
	if (Menu)
	{
		const bool bStarted = Game.state == "play";
		const bool bFirst = Hit(EKeys::Enter) || Hit(EKeys::One) || Hit(EKeys::Gamepad_FaceButton_Bottom), bSecond = Hit(EKeys::Two);
		if (!bFirst && !bSecond) return;
		if (!bStarted && HasSave && bFirst) { if (!Game.resume(ReadData(SaveFile()))) HasSave = false; }
		if (Game.state != "play") Game.start();
		else if (bStarted && bSecond && !Game.story.mission.empty()) { const std::string Id = Game.story.mission; if (Game.player->car) Game.leaveCar(); Game.restart(Id); }
		Menu = false;
		return;
	}
	kg::Controls& K = Game.keys;
	const auto Axis = [&](const FKey& K1) { const double V = C.GetInputAnalogKeyState(K1); return FMath::Abs(V) < 0.2 ? 0.0 : V; };
	K.right = FMath::Clamp((Down(EKeys::D) || Down(EKeys::Right) ? 1.0 : 0.0) - (Down(EKeys::A) || Down(EKeys::Left) ? 1.0 : 0.0) + Axis(EKeys::Gamepad_LeftX), -1.0, 1.0);
	K.back = FMath::Clamp((Down(EKeys::S) || Down(EKeys::Down) ? 1.0 : 0.0) - (Down(EKeys::W) || Down(EKeys::Up) ? 1.0 : 0.0) - Axis(EKeys::Gamepad_LeftY), -1.0, 1.0);
	K.run = Down(EKeys::LeftShift) || Down(EKeys::Gamepad_LeftShoulder);
	K.attack = Down(EKeys::LeftMouseButton) || Down(EKeys::Gamepad_RightShoulder);
	K.block = Down(EKeys::RightMouseButton) || Down(EKeys::Gamepad_LeftTrigger);
	K.brake = Down(EKeys::SpaceBar) || Down(EKeys::Gamepad_FaceButton_Bottom);
	const std::pair<const char*, std::pair<FKey, FKey>> Press[] = {{"jump", {EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom}}, {"attack", {EKeys::LeftMouseButton, EKeys::Gamepad_RightShoulder}}, {"heavy", {EKeys::Q, EKeys::Gamepad_FaceButton_Top}}, {"dodge", {EKeys::LeftAlt, EKeys::Gamepad_FaceButton_Right}}, {"crouch", {EKeys::C, EKeys::Gamepad_RightThumbstick}}, {"weapon", {EKeys::Tab, EKeys::Gamepad_DPad_Up}}, {"throw", {EKeys::G, EKeys::Gamepad_DPad_Right}}};
	for (const auto& P : Press) if (Hit(P.second.first) || Hit(P.second.second)) K.hit.insert(P.first);
	if (Hit(EKeys::E) || Hit(EKeys::Gamepad_FaceButton_Left)) Game.use();
	else if (Hit(EKeys::SpaceBar) && !Game.lines.empty()) { Game.nextLine(); K.hit.clear(); }
	for (size_t I = 0; I < 4; I++) if (Hit(Digit[I])) Game.pick(I);
	float MouseX = 0, MouseY = 0;
	C.GetInputMouseDelta(MouseX, MouseY);
	Game.player->look -= MouseX * 0.05 + Axis(EKeys::Gamepad_RightX) * 2.6 * Seconds;
	Game.player->pitch = FMath::Clamp(Game.player->pitch + MouseY * 0.04 + Axis(EKeys::Gamepad_RightY) * 1.8 * Seconds, -1.2, 0.5);
}

AKatanaWorld::AKatanaWorld()
{
	PrimaryActorTick.bCanEverTick = true;
	Base = CreateDefaultSubobject<USceneComponent>(TEXT("Base"));
	RootComponent = Base;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Base);
	Camera->SetFieldOfView(90.f);
	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Base);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetAtmosphereSunLight(true);
	USkyAtmosphereComponent* Air = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Air"));
	Air->SetupAttachment(Base);
	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Base);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(Base);
}

UObject* AKatanaWorld::Load(const FString& Path)
{
	if (Path.IsEmpty()) return nullptr;
	if (const TObjectPtr<UObject>* Old = Loaded.Find(Path)) return *Old;
	UObject* O = StaticLoadObject(UObject::StaticClass(), nullptr, *Path);
	if (!O) UE_LOG(LogTemp, Warning, TEXT("katana: %s was not found; run Content/Python/katana_import.py"), *Path);
	Loaded.Add(Path, O);
	return O;
}

UStaticMeshComponent* AKatanaWorld::NewStatic(UStaticMesh* Mesh)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);      // quem colide sao as regras, com o chao de data/*.ground
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(Base);
	C->RegisterComponent();
	return C;
}

UKatanaBody* AKatanaWorld::NewSkeletal(USkeletalMesh* Mesh)
{
	UKatanaBody* C = NewObject<UKatanaBody>(this);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetSkeletalMesh(Mesh);
	C->SetupAttachment(Base);
	C->RegisterComponent();
	return C;
}

void AKatanaWorld::BeginPlay()
{
	Super::BeginPlay();
	Play = MakeShared<FKatanaPlay>();
	const FString Data = FPaths::ProjectContentDir() / TEXT("Katana/data");
	Play->World = this;
	Play->Game.ui = Play.Get();
	Play->Assets = kg::Json::parse(ReadData(Data / TEXT("assets.json")));
	Play->Sway = kg::Json::parse(ReadData(Data / TEXT("rules.json")))["sway"];
	Play->FarRules = kg::Json::parse(ReadData(Data / TEXT("rules.json")))["far"];
	Play->HasSave = FPaths::FileExists(Play->SaveFile());
	if (!Play->Game.load([Data](const std::string& P) { return ReadData(Data / Text(P)); }, FPlatformTime::Cycles()))
	{
		UE_LOG(LogTemp, Error, TEXT("katana: %s"), *Text(Play->Game.bad));
		return;
	}
	Play->Game.open(Play->Game.data["place"].s);
	if (!Play->Game.settle()) { UE_LOG(LogTemp, Error, TEXT("katana: %s"), *Text(Play->Game.bad)); return; }
	if (APlayerController* C = GetWorld()->GetFirstPlayerController())
	{
		C->SetViewTarget(this);
		C->SetInputMode(FInputModeGameOnly());
		if (AKatanaHUD* H = Cast<AKatanaHUD>(C->GetHUD())) H->World = this;
	}
}

void AKatanaWorld::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Play) Play->Game.ui = nullptr;
	Play.Reset();
	Super::EndPlay(Reason);
}

void AKatanaWorld::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APlayerController* C = GetWorld()->GetFirstPlayerController();
	if (!Play || !C || !Play->Game.ground || !Play->Game.bad.empty()) return;
	const double Seconds = FMath::Min(DeltaSeconds, 0.1f);
	Play->Keys(*C, Seconds);
	if (!Play->Menu)
	{
		Play->NoteTime -= Seconds;
		Play->CardTime -= Seconds;
		for (Play->Rest += Seconds; Play->Rest >= kg::STEP; Play->Rest -= kg::STEP) { Play->Game.step(); KatanaExtra::EachStep(Play->Game, kg::STEP); }
	}
	Play->Game.player->view(Seconds);
	Play->Update();
}

void AKatanaHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!World || !World->Play || !Canvas) return;
	const FKatanaPlay& P = *World->Play;
	const kg::Game& G = P.Game;
	const float W = Canvas->ClipX, H = Canvas->ClipY, S = H / 720.f;
	UFont* Font = GEngine->GetLargeFont();
	const FLinearColor White(1, 1, 1, 1), Gold(1.f, 0.86f, 0.45f, 1.f), Shade(0.02f, 0.03f, 0.05f, 0.85f);
	const auto Middle = [&](const std::string& T, float Y, const FLinearColor& Color, float Size) { float TW = 0, TH = 0; GetTextSize(Text(T), TW, TH, Font, Size * S); DrawText(Text(T), Color, (W - TW) / 2, Y * S, Font, Size * S); };
	if (!G.bad.empty()) { Middle(G.bad, 340, Gold, 1.f); return; }
	if (!G.player || !G.ground) return;
	if (P.Menu)
	{
		DrawRect(Shade, 0, 0, W, H);
		Middle(G.data["title"].s, 170, White, 2.4f);
		const bool bStarted = G.state == "play";
		Middle("1  " + G.say(bStarted ? "resume" : P.HasSave ? "continue" : "new"), 320, Gold, 1.2f);
		if (bStarted && !G.story.mission.empty()) Middle("2  " + G.say("again"), 360, Gold, 1.2f);
		if (!bStarted && P.HasSave) Middle("2  " + G.say("new"), 360, Gold, 1.2f);
		Middle(G.say("keys"), 480, White, 0.8f);
		return;
	}
	DrawText(Text(G.goalText()), White, 32 * S, 26 * S, Font, 1.1f * S);
	DrawText(Text(G.say("money", {kg::number(G.story.money)})), White, W - 130 * S, 26 * S, Font, 1.1f * S);
	if (G.timer > 0) Middle(kg::number(G.timer), 24, Gold, 1.3f);
	DrawRect(FLinearColor(0, 0, 0, 0.6f), 32 * S, 674 * S, 260 * S, 11 * S);
	DrawRect(FLinearColor(0.7f, 0.09f, 0.05f, 1.f), 32 * S, 674 * S, 260 * S * static_cast<float>(G.player->health / G.player->full), 11 * S);
	if (G.player->life) DrawRect(Gold, 32 * S, 688 * S, 260 * S * static_cast<float>(G.player->life->stamina / 100), 5 * S);
	if (G.prompt.on()) Middle(G.prompt.text, 610, White, 1.1f);
	if (P.NoteTime > 0) Middle(P.Note, 130, White, 1.4f);
	const kg::Target T = G.canAct() ? G.target() : kg::Target();
	if (T.on)
	{
		const FVector At = Project(Where(T.pos + kg::V3(0, 2, 0)));
		if (At.Z > 0) DrawText(Text(G.say("metres", {kg::number(kg::dist(T.pos, G.player->pos))})), Gold, static_cast<float>(At.X), static_cast<float>(At.Y), Font, 0.9f * S);
	}
	if (!P.Line.empty() || !P.Choices.empty())
	{
		DrawRect(Shade, W * 0.12f, 500 * S, W * 0.76f, 170 * S);
		Middle(P.Who, 510, Gold, 0.9f);
		Middle(P.Choices.empty() ? P.Line : P.Ask, 540, White, 1.1f);
		float Y = 575;
		for (size_t I = 0; I < P.Choices.size(); I++, Y += 26) Middle(std::to_string(I + 1) + ". " + P.Choices[I], Y, Gold, 1.f);
	}
	if (P.CardTime > 0) { DrawRect(FLinearColor(0, 0, 0, static_cast<float>(FMath::Min(P.CardTime, 1.0))), 0, 0, W, H); Middle(P.CardTitle, 300, White, 2.2f); Middle(P.CardText, 380, White, 1.f); }
}

AKatanaGameMode::AKatanaGameMode()
{
	HUDClass = AKatanaHUD::StaticClass();
	DefaultPawnClass = nullptr;
}

void AKatanaGameMode::StartPlay()
{
	Super::StartPlay();
	GetWorld()->SpawnActor<AKatanaWorld>();
}
