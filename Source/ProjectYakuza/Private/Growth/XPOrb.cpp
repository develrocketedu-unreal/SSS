// Fill out your copyright notice in the Description page of Project Settings.


#include "Growth/XPOrb.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Growth/GrowthComponent.h"
#include "Character/ProjectYakuzaCharacter.h"

AXPOrb::AXPOrb()
{
	//오브 대량생성시 불필요한 Tick 제거
	PrimaryActorTick.bCanEverTick = true;
	
	//경험치 획득 판정을 위한 구체 충돌 컴포넌트 생성
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	
	SetRootComponent(Collision);
	
	//초기 획득 반경은 80cm
	Collision->InitSphereRadius(80.0f);
	
	//Overlap판정만 수행
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	
	Collision->SetCollisionObjectType(ECC_WorldDynamic);
	
	//모든 충돌 채널 무시
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	
	//Pawn 채널과 Overlap만 켬
	Collision->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
	
	Collision->SetGenerateOverlapEvents(true);
	
	//오브가 AI 내비게이션에 영향을 않주게함
	Collision->SetCanEverAffectNavigation(false);
	
	//오브 메시 생성
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	
	Mesh->SetupAttachment(Collision);
	
	//SphereComponent에서 실제 충돌 판정 처리
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	
	//오브의 그림자 제거
	Mesh->SetCastShadow(false);
	
}

// Called when the game starts or when spawned
void AXPOrb::BeginPlay()
{
	Super::BeginPlay();
	
	//획득 범위 진입 이벤트 등록
	Collision->OnComponentBeginOverlap.AddDynamic(this,&AXPOrb::OnOverlap);
	
	//생성 시점에 이미 범위안에 있는 플레이어도 처리
	TArray<AActor*> OverlappingActors;
	
	Collision->GetOverlappingActors(OverlappingActors,AProjectYakuzaCharacter::StaticClass());
	
	for (AActor* Actor : OverlappingActors)
	{
		OnOverlap(Collision,Actor,nullptr,INDEX_NONE,false,FHitResult());
		
		if (bCollected)
		{
			break;
		}
	}
	
}

void AXPOrb::OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	//이미 획득한 오브와 유효하지 않은 액터 제외
	if (bCollected || !IsValid(OtherActor))
	{
		return;
	}
	
	//몬스터의 경험치 획득 방지
	AProjectYakuzaCharacter* Player = Cast<AProjectYakuzaCharacter>(OtherActor);
	
	if (!Player || !Player->IsPlayerControlled())
	{
		return;
	}
	
	//플레이어가 보유한 성장 컴포넌트 조회
	UGrowthComponent* Growth = Player->FindComponentByClass<UGrowthComponent>();
	
	if (!IsValid(Growth))
	{
		UE_LOG(LogTemp,Warning,TEXT("[XPOrb] GrowthComponent not found"));
		
		return;
	}
	
	//경험치 지급 중 재진입으로 인한 중복 획득 방지
	bCollected = true;
	
	//경험치 지급 실패시 오브 유지
	if (!Growth->TryAddXP(XPAmount))
	{
		bCollected = false;
		return;
	}
	
	//획득 완료 후 추가 충돌 차단
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	
	//개발단계에서 획득 결과를 검증하기 위한 로그
	UE_LOG(LogTemp, Log, TEXT("[XPOrb] + %d XP | Level=%d | XP=%d/%d | Choices=%d"), XPAmount, Growth->GetLevel(), Growth->GetXP(),
		Growth->GetRequiredXP(),Growth->GetPendingChoices());
	
	//경험치 지급이 완료된 오브 제거
	Destroy();
}
