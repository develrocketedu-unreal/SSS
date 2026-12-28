// Fill out your copyright notice in the Description page of Project Settings.


#include "Growth/XPOrb.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Growth/GrowthComponent.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Engine/World.h"

AXPOrb::AXPOrb()
{
	// 경험치 획득은 Overlap 이벤트로 처리하므로 오브의 Tick을 비활성화한다.
	PrimaryActorTick.bCanEverTick = false;

	// 경험치 획득 판정을 위한 구체 충돌 컴포넌트 생성
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));

	SetRootComponent(Collision);

	// 초기 획득 반경은 80cm
	Collision->InitSphereRadius(80.0f);

	// Overlap 판정만 수행
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	Collision->SetCollisionObjectType(ECC_WorldDynamic);

	// 모든 충돌 채널 무시
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);

	// Pawn 채널과 Overlap만 켬
	Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);

	Collision->SetGenerateOverlapEvents(true);

	// 오브 생성 및 제거가 AI 내비게이션에 영향을 주지 않도록 한다.
	Collision->SetCanEverAffectNavigation(false);

	// 오브 메시 생성
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));

	Mesh->SetupAttachment(Collision);

	// SphereComponent에서 실제 충돌 판정 처리
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);

	// 오브의 그림자 제거
	Mesh->SetCastShadow(false);
}

bool AXPOrb::Initialize(int32 InXPAmount)
{
	// 유효하지 않은 경험치량으로 오브가 생성되는 것을 방지한다.
	if (InXPAmount <= 0)
	{
		return false;
	}

	// BeginPlay가 시작되었거나 획득 처리 중인 오브의 경험치량이 변경되는 것을 방지한다.
	if (HasActorBegunPlay() || IsActorBeginningPlay() || bCollected)
	{
		return false;
	}

	// BeginPlay에서 즉시 획득되더라도 지정된 경험치량을 지급한다.
	XPAmount = InXPAmount;

	return true;
}

bool AXPOrb::TrySpawn(UWorld* World,TSubclassOf<AXPOrb> OrbClass,const FVector& Location,int32 InXPAmount,AXPOrb** OutOrb)
{
	// 생성 실패 시 이전 오브 참조가 남지 않도록 초기화한다.
	if (OutOrb)
	{
		*OutOrb = nullptr;
	}

	// 오브를 생성할 월드와 클래스의 유효성을 검사한다.
	if (!IsValid(World) || !IsValid(OrbClass.Get()))
	{
		return false;
	}

	// 추상 클래스는 실제 액터로 생성할 수 없다.
	if (OrbClass->HasAnyClassFlags(CLASS_Abstract))
	{
		return false;
	}

	// 잘못된 경험치량으로 불필요한 액터가 생성되는 것을 방지한다.
	if (InXPAmount <= 0)
	{
		return false;
	}

	// 유효하지 않은 위치에 오브가 생성되는 것을 방지한다.
	if (Location.ContainsNaN())
	{
		return false;
	}

	const FTransform SpawnTransform(FRotator::ZeroRotator,Location);

	// BeginPlay 이전에 경험치량을 설정하기 위해 지연 생성한다.
	AXPOrb* Orb = World->SpawnActorDeferred<AXPOrb>(OrbClass,SpawnTransform,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

	// 액터 생성에 실패한 경우 초기화를 진행하지 않는다.
	if (!IsValid(Orb))
	{
		return false;
	}

	// 생성 직후 획득되더라도 올바른 경험치가 지급되도록 초기화한다.
	if (!Orb->Initialize(InXPAmount))
	{
		// 초기화에 실패한 오브가 월드에 남지 않도록 제거한다.
		Orb->Destroy();

		return false;
	}

	// 오브 생성 절차를 완료한다.
	// BeginPlay에서 플레이어가 즉시 획득할 수 있다.
	Orb->FinishSpawning(SpawnTransform);

	// 생성 이후에도 존재하는 오브만 호출자에게 전달한다.
	if (OutOrb && IsValid(Orb))
	{
		*OutOrb = Orb;
	}

	return true;
}

// Called when the game starts or when spawned
void AXPOrb::BeginPlay()
{
	Super::BeginPlay();

	// 획득 범위 진입 이벤트 등록
	Collision->OnComponentBeginOverlap.AddDynamic(this, &AXPOrb::OnOverlap);

	// 생성 시점에 이미 범위 안에 있는 플레이어도 처리
	TArray<AActor*> OverlappingActors;

	Collision->GetOverlappingActors(OverlappingActors, AProjectYakuzaCharacter::StaticClass());

	for (AActor* Actor : OverlappingActors)
	{
		OnOverlap(Collision, Actor, nullptr, INDEX_NONE, false, FHitResult());

		if (bCollected)
		{
			break;
		}
	}
}

void AXPOrb::OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	// 이미 획득한 오브와 유효하지 않은 액터 제외
	if (bCollected || !IsValid(OtherActor))
	{
		return;
	}

	// 몬스터의 경험치 획득 방지
	AProjectYakuzaCharacter* Player = Cast<AProjectYakuzaCharacter>(OtherActor);

	if (!Player || !Player->IsPlayerControlled())
	{
		return;
	}

	// 플레이어가 보유한 성장 컴포넌트 조회
	UGrowthComponent* Growth = Player->FindComponentByClass<UGrowthComponent>();

	if (!IsValid(Growth))
	{
		UE_LOG(LogTemp, Warning, TEXT("[XPOrb] GrowthComponent not found"));

		return;
	}

	// 경험치 지급 중 재진입으로 인한 중복 획득 방지
	bCollected = true;

	// 경험치 지급 실패 시 오브 유지
	if (!Growth->TryAddXP(XPAmount))
	{
		bCollected = false;
		return;
	}

	// 획득 완료 후 추가 충돌 차단
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 개발 단계에서 획득 결과를 검증하기 위한 로그
	UE_LOG(LogTemp, Log, TEXT("[XPOrb] + %d XP | Level=%d | XP=%d/%d | Choices=%d"), XPAmount, Growth->GetLevel(), Growth->GetXP(),
		Growth->GetRequiredXP(), Growth->GetPendingChoices());

	// 경험치 지급이 완료된 오브 제거
	Destroy();
}
