#pragma once

#include "CoreMinimal.h"
#include "Combat/Enemy/EnemyTarget.h"
#include "Combat/Enemy/EnemySweep.h"
#include "Engine/HitResult.h"

// 함수의 참조 매개변수로 사용하므로 전방 선언한다.
struct FProjectileData;
class UMassEnemySubsystem;
class UWorld;

/**
 * 투사체의 충돌 후보 탐색 및 정렬을 담당한다.
 *
 * 기존 공간 분할 및 충돌 계산 기능을 재사용하며,
 * 실제 피해 적용과 투사체 생명주기는
 * ProjectileSubsystem에서 관리한다.
 */
namespace ProjectileCollision
{
	/**
	 * 투사체 이동 구간에서 발견한 Mass 충돌 후보.
	 *
	 * Mass Fragment의 주소를 직접 보관하지 않고
	 * 대상 식별 정보와 최초 충돌 시각만 저장한다.
	 */
	struct FMassHit
	{
		// 충돌한 Mass 적의 식별 정보.
		// 기존 GAS 및 Mass 공통 대상 구조를 재사용한다.
		FEnemyTarget Target;

		// 현재 이동 구간에서 최초로 충돌한 시각.
		// 0.0은 시작점, 1.0은 도착점을 의미한다.
		double Time = 0.0;
	};

	/**
	 * Mass 충돌 후보를 저장하는 임시 배열.
	 *
	 * 소수의 후보는 인라인 저장 공간을 사용하여
	 * 반복적인 동적 메모리 할당을 줄인다.
	 *
	 * 8개는 최대 충돌 수가 아니며,
	 * 초과하는 경우 필요한 만큼 확장된다.
	 */
	using FMassHitList = TArray<FMassHit, TInlineAllocator<8>>;

	/**
	 * 투사체와 충돌한 GAS 적 후보.
	 *
	 * 실제 충돌 정보는 원본 FHitResult 배열에 유지하고,
	 * 대상 식별자와 배열 인덱스만 저장한다.
	 *
	 * 후보 정렬 과정에서 FHitResult 전체가
	 * 반복적으로 복사되는 비용을 줄인다.
	 */
	struct FActorHit
	{
		// 기존 GAS 및 Mass 공통 대상 식별 구조를 재사용한다.
		FEnemyTarget Target;

		// 원본 월드 충돌 결과 배열의 인덱스.
		int32 HitIndex = INDEX_NONE;

		// 이동 구간에서 최초로 충돌한 정규화 시각.
		double Time = 0.0;
	};

	/**
	 * GAS 적 충돌 후보를 저장하는 임시 배열.
	 *
	 * 소수의 충돌 후보는 인라인 저장 공간을 사용하며,
	 * 8개를 초과하면 필요한 만큼 확장한다.
	 */
	using FActorHitList = TArray<FActorHit, TInlineAllocator<8>>;

	/**
	 * 한 투사체의 이동 구간에서 탐색한 월드 충돌 결과.
	 *
	 * GAS 적 충돌 후보와 탄환을 차단하는 월드 충돌을
	 * 하나의 탐색 결과로 관리한다.
	 */
	struct FWorldHits
	{
		// 엔진의 다중 충돌 탐색 결과를 보관한다.
		// GAS 피해 적용 시 실제 FHitResult를 재사용한다.
		TArray<FHitResult> RawHits;

		// 중복 대상과 기존 피격 대상을 제외한 GAS 적 후보.
		FActorHitList ActorHits;

		// 탄환을 차단하는 가장 가까운 월드 충돌 시각.
		// 충돌이 없으면 기존 EnemySweep의 NoHit을 사용한다.
		double BlockTime = EnemySweep::NoHit;

		// 월드 충돌의 원본 FHitResult 인덱스.
		// 향후 벽 충돌 이펙트 및 디버그 표시에 활용한다.
		int32 BlockHitIndex = INDEX_NONE;

		/**
		 * 이전 투사체의 탐색 결과만 초기화한다.
		 * 기존에 확보한 배열 저장 공간은 재사용한다.
		 */
		void Reset()
		{
			RawHits.Reset();
			ActorHits.Reset();

			BlockTime = EnemySweep::NoHit;
			BlockHitIndex = INDEX_NONE;
		}
	};

	/**
	 * Mass 및 GAS 충돌 후보를 통합하여 반환하는 단일 충돌 정보.
	 *
	 * 기존 FEnemyTarget을 재사용하여 대상 종류를 식별한다.
	 * 실제 피해 적용에 필요한 최소한의 정보만 전달한다.
	 */
	struct FOrderedHit
	{
		// Mass 엔티티 또는 GAS 액터를 나타내는 공통 대상.
		FEnemyTarget Target;

		// 이동 구간에서 최초로 충돌한 정규화 시각.
		double Time = 0.0;

		// GAS 피해 적용에 필요한 원본 FHitResult 인덱스.
		// Mass 대상은 원본 월드 충돌 정보가 없으므로 INDEX_NONE을 사용한다.
		int32 HitIndex = INDEX_NONE;
	};

	/**
	 * 정렬된 Mass 및 GAS 충돌 후보의 현재 탐색 위치를 관리한다.
	 *
	 * 두 배열을 별도의 통합 배열로 복사하지 않고
	 * 필요한 충돌 후보만 순서대로 조회할 수 있도록 한다.
	 *
	 * 투사체의 한 번의 이동 구간에서만 사용한다.
	 */
	struct FHitCursor
	{
		// 다음에 확인할 Mass 충돌 후보의 인덱스.
		int32 MassIndex = 0;

		// 다음에 확인할 GAS 충돌 후보의 인덱스.
		int32 ActorIndex = 0;
	};

	/**
	 * 투사체 이동 구간과 충돌하는 Mass 적을 탐색한다.
	 *
	 * 사망한 적과 기존 피격 대상을 제외하고,
	 * 최초 충돌 시각이 빠른 순서로 결과를 정렬한다.
	 *
	 * 실제 피해 적용과 관통 횟수 차감은 수행하지 않는다.
	 *
	 * @param Mass        현재 월드의 Mass 적 서브시스템
	 * @param Projectile  현재 투사체의 런타임 데이터
	 * @param Start       이동 구간의 시작 위치
	 * @param End         이동 구간의 도착 위치
	 * @param Before      충돌 후보로 허용할 시각의 배타적 상한
	 * @param OutHits     충돌 후보를 저장할 출력 배열
	 */
	void CollectMassHits(const UMassEnemySubsystem& Mass, const FProjectileData& Projectile, const FVector& Start,
		const FVector& End, double Before, FMassHitList& OutHits);

	/**
	 * 투사체 이동 구간에서 GAS 적과 월드 충돌을 탐색한다.
	 *
	 * 발사자와 기존 피격 대상을 제외하고,
	 * 동일한 적의 여러 컴포넌트가 충돌한 경우
	 * 최초 충돌 정보만 유지한다.
	 *
	 * 탄환을 차단하는 월드 충돌 시각과 동일하거나
	 * 이후에 충돌한 적은 후보에서 제외한다.
	 *
	 * 실제 피해 적용 및 관통 횟수 차감은 수행하지 않는다.
	 *
	 * @param World       현재 투사체가 존재하는 월드
	 * @param Projectile  현재 투사체의 런타임 데이터
	 * @param Start       이동 구간 시작 위치
	 * @param End         이동 구간 종료 위치
	 * @param OutHits     월드 충돌 탐색 결과
	 */
	void CollectWorldHits(UWorld& World, const FProjectileData& Projectile, const FVector& Start,
		const FVector& End, FWorldHits& OutHits);

	/**
	 * 정렬된 Mass 및 GAS 충돌 후보 중
	 * 다음으로 충돌하는 대상을 하나 반환한다.
	 *
	 * 두 배열의 현재 후보만 비교하고 선택한 배열의
	 * 탐색 위치만 증가시켜 불필요한 복사와 재정렬을 방지한다.
	 *
	 * 동일한 충돌 시각에서는 기존 월드 충돌 우선 규칙에 따라
	 * GAS 대상을 우선하며, 월드 장애물과 동일하거나
	 * 이후에 충돌한 대상은 반환하지 않는다.
	 *
	 * 후보가 없거나 탐색 위치가 유효하지 않은 경우
	 * 기존 탐색 위치와 출력 결과를 변경하지 않는다.
	 *
	 * @param MassHits   충돌 시각 순으로 정렬된 Mass 후보
	 * @param WorldHits  GAS 후보 및 월드 장애물 충돌 정보
	 * @param Cursor     현재 충돌 후보 탐색 위치
	 * @param OutHit     다음으로 충돌하는 대상
	 * @return 충돌 후보 반환 성공 여부
	 */
	bool TryGetNextHit(const FMassHitList& MassHits, const FWorldHits& WorldHits, FHitCursor& Cursor, FOrderedHit& OutHit);
}